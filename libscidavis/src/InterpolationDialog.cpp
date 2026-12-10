/***************************************************************************
    File                 : InterpolationDialog.cpp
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
#include "InterpolationDialog.h"
#include "ApplicationWindow.h"
#include "ColorButton.h"
#include "Graph.h"
#include "Interpolation.h"
#include "RecalcEngine.h"

#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QVBoxLayout>
#include <memory>

InterpolationDialog::InterpolationDialog(QWidget *parent, Qt::WindowFlags fl) : QDialog(parent, fl)
{
    setWindowTitle(tr("Interpolation Options"));
    setObjectName(QStringLiteral("InterpolationDialog"));
    setAccessibleName(tr("Interpolation Options"));
    setSizeGripEnabled(true);
    setMinimumWidth(460);

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent);
    QVBoxLayout *mainLayout = new QVBoxLayout(this);

    d_frame = new XFunctionDialogFrame(QStringLiteral("Interpolate"), app, this, true, true, true);

    QGroupBox *gb1 = new QGroupBox(tr("Interpolation Settings"), this);
    gb1->setObjectName(QStringLiteral("InterpSettingsGroup"));
    QGridLayout *gl1 = new QGridLayout(gb1);

    gl1->addWidget(new QLabel(tr("Method"), gb1), 0, 0);
    boxMethod = new QComboBox(gb1);
    boxMethod->setObjectName(QStringLiteral("InterpMethodCombo"));
    boxMethod->setAccessibleName(tr("Interpolation Method"));
    boxMethod->addItem(tr("Linear"), int(Interpolation::Linear));
    boxMethod->addItem(tr("Cubic"), int(Interpolation::Cubic));
    boxMethod->addItem(tr("Akima"), int(Interpolation::Akima));
    gl1->addWidget(boxMethod, 0, 1);

    gl1->addWidget(new QLabel(tr("Number of Points"), gb1), 1, 0);
    boxPoints = new QSpinBox(gb1);
    boxPoints->setObjectName(QStringLiteral("InterpPointsSpin"));
    boxPoints->setAccessibleName(tr("Number of Points"));
    boxPoints->setRange(3, 100000);
    boxPoints->setValue(1000);
    gl1->addWidget(boxPoints, 1, 1);

    gl1->addWidget(new QLabel(tr("Color"), gb1), 2, 0);
    btnColor = new ColorButton(gb1);
    btnColor->setObjectName(QStringLiteral("InterpColorBtn"));
    btnColor->setAccessibleName(tr("Curve Color"));
    btnColor->setColor(QColor(Qt::red));
    gl1->addWidget(btnColor, 2, 1);

    d_frame->addToLayout(mainLayout, gb1);
    boxName = d_frame->curveCombo();
    boxStart = d_frame->fromEdit();
    boxEnd = d_frame->toEdit();

    QHBoxLayout *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    buttonFit = new QPushButton(tr("&Interpolate"), this);
    buttonFit->setObjectName(QStringLiteral("InterpOkBtn"));
    buttonFit->setAccessibleName(tr("Interpolate"));
    buttonFit->setDefault(true);
    buttonCancel = new QPushButton(tr("&Close"), this);
    buttonCancel->setObjectName(QStringLiteral("InterpCancelBtn"));
    buttonCancel->setAccessibleName(tr("Close"));
    btnRow->addWidget(buttonFit);
    btnRow->addWidget(buttonCancel);
    mainLayout->addLayout(btnRow);

    connect(buttonFit, &QPushButton::clicked, this, &InterpolationDialog::interpolate);
    connect(buttonCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(d_frame, &XFunctionDialogFrame::themeLoaded, this,
            &InterpolationDialog::applySettings);
    connect(d_frame, &XFunctionDialogFrame::themeRequestedForSave, this,
            [this](QVariantMap &out) { out = currentSettings(); });
}

QVariantMap InterpolationDialog::currentSettings() const
{
    QVariantMap m;
    d_frame->writeCommonTheme(m);
    m.insert(QStringLiteral("method"), boxMethod->currentData().toInt());
    m.insert(QStringLiteral("points"), boxPoints->value());
    m.insert(QStringLiteral("color"), btnColor->color().name());
    return m;
}

void InterpolationDialog::applySettings(const QVariantMap &s)
{
    d_frame->applyCommonTheme(s);
    if (s.contains(QStringLiteral("method"))) {
        int idx = boxMethod->findData(s.value(QStringLiteral("method")).toInt());
        if (idx >= 0)
            boxMethod->setCurrentIndex(idx);
    }
    if (s.contains(QStringLiteral("points")))
        boxPoints->setValue(std::clamp(s.value(QStringLiteral("points")).toInt(), 3, 100000));
    if (s.contains(QStringLiteral("color"))) {
        QColor c(s.value(QStringLiteral("color")).toString());
        if (c.isValid())
            btnColor->setColor(c);
    }
}

void InterpolationDialog::accept()
{
    interpolate();
}

void InterpolationDialog::interpolate()
{
    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent());
    if (!app) {
        QDialog::accept();
        return;
    }

    bool okFrom = false, okTo = false;
    const double xFrom = d_frame->effectiveFrom(&okFrom);
    const double xTo = d_frame->effectiveTo(&okTo);
    if (!okFrom || !okTo || !(xFrom < xTo)) {
        QMessageBox::warning(this, tr("Input error"),
                             tr("Please enter valid X limits that satisfy Xmin < Xmax."));
        return;
    }

    const int method = boxMethod->currentData().toInt();
    const int nPts = boxPoints->value();
    const QColor color = btnColor->color();
    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("Interpolate"), settings);
    const RecalcManager::RecalcMode rMode = d_frame->selectedRecalcMode();

    Graph *g = d_frame->graph();
    Table *srcTbl = d_frame->selectedTable();
    const bool plotCurve = d_frame->plotResultToGraph();
    QScopedValueRollback<bool> logGuard(app->writeFitResultsToLog, d_frame->writeToLog());

    std::unique_ptr<Interpolation> interp;
    QString curveTitle;
    QStringList curvesBefore;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        interp.reset(new Interpolation(app, g, curveTitle, xFrom, xTo, method));
    } else if (srcTbl) {
        interp.reset(new Interpolation(app, method));
        interp->setDataFromTable(srcTbl, d_frame->selectedXColumnName(),
                                 d_frame->selectedYColumnName(), d_frame->selectedStartRow(),
                                 d_frame->selectedEndRow(), xFrom, xTo);
    }
    if (!interp || interp->error())
        return;

    interp->setMethod(method);
    interp->setOutputPoints(nPts);
    interp->setColor(color);
    interp->setPlotResult(plotCurve && g != nullptr);
    if (interp->error() || !interp->run())
        return;

    Table *outSheet = nullptr;
    const auto outDest = d_frame->outputDestination();
    if (outDest != XFunctionDialogFrame::OutputNone && !interp->lastOutputX().empty()) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl
                : nullptr;
        const Column *srcX = srcTbl
                ? srcTbl->column(d_frame->selectedXColumnName())
                : nullptr;
        outSheet = RecalcManager::writeCurveResultSheet(
                app, targetBookTbl, QStringLiteral("Interpolate"), tr("Interpolate"), srcX,
                tr("Interpolated Y"), QString(), interp->lastOutputX(), interp->lastOutputY(),
                g == nullptr);
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        linkParams.insert(QStringLiteral("method"), method);
        linkParams.insert(QStringLiteral("points"), nPts);
        linkParams.insert(QStringLiteral("xFrom"), xFrom);
        linkParams.insert(QStringLiteral("xTo"), xTo);
        linkParams.insert(QStringLiteral("color"), color.name());
        if (g && !curveTitle.isEmpty()) {
            const QStringList curvesAfter = g->curvesList();
            QString outCurveTitle;
            for (int i = curvesAfter.size() - 1; i >= 0; --i) {
                if (!curvesBefore.contains(curvesAfter[i])) {
                    outCurveTitle = curvesAfter[i];
                    break;
                }
            }
            if (!outCurveTitle.isEmpty()) {
                const int linkId = RecalcManager::instance(app)->registerLink(
                        app, g, srcTbl, curveTitle, outCurveTitle, RecalcManager::OpInterpolate,
                        linkParams, outSheet, rMode);
                linkRegistered = (linkId > 0);
            }
        } else if (!g && outSheet) {
            linkParams.insert(QStringLiteral("xCol"), d_frame->selectedXColumnName());
            linkParams.insert(QStringLiteral("yCol"), d_frame->selectedYColumnName());
            linkParams.insert(QStringLiteral("startRow"), d_frame->selectedStartRow());
            linkParams.insert(QStringLiteral("endRow"), d_frame->selectedEndRow());
            const QString wsLabel = QStringLiteral("%1:%2")
                                            .arg(d_frame->selectedXColumnName(),
                                                 d_frame->selectedYColumnName());
            const int linkId = RecalcManager::instance(app)->registerLink(
                    app, nullptr, srcTbl, wsLabel, QString(), RecalcManager::OpInterpolate,
                    linkParams, outSheet, rMode);
            linkRegistered = (linkId > 0);
        }
    }
    if (!linkRegistered && srcTbl && outSheet) {
        RecalcManager::instance(app)->markStaticResultTable(srcTbl, outSheet, tr("Interpolate"));
    }

    QDialog::accept();
}

void InterpolationDialog::setGraph(Graph *g)
{
    graph = g;
    d_src_table = nullptr;
    d_frame->setPlotResultToGraph(g != nullptr);
    d_frame->initializeInput(g, nullptr);
    if (g)
        connect(g, SIGNAL(dataRangeChanged()), this, SLOT(changeDataRange()),
                Qt::UniqueConnection);
}

void InterpolationDialog::setSourceTable(Table *t)
{
    graph = nullptr;
    d_src_table = t;
    d_frame->setPlotResultToGraph(false);
    d_frame->initializeInput(nullptr, t);
}

void InterpolationDialog::activateCurve(const QString &curveName)
{
    d_frame->setActiveCurveName(curveName);
}

void InterpolationDialog::changeDataRange()
{
    if (!graph)
        return;
    double start = 0.0, end = 0.0;
    graph->range(graph->curveIndex(d_frame->selectedCurveName()), start, end);
    if (start < end)
        d_frame->setRangeFromExact(start, end);
}
