/***************************************************************************
    File                 : PolynomFitDialog.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Fit polynomial dialog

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
#include "PolynomFitDialog.h"
#include "ApplicationWindow.h"
#include "ColorButton.h"
#include "Graph.h"
#include "PolynomialFit.h"
#include "RecalcEngine.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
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

PolynomFitDialog::PolynomFitDialog(QWidget *parent, Qt::WindowFlags fl) : QDialog(parent, fl)
{
    setWindowTitle(tr("Polynomial Fit"));
    setObjectName(QStringLiteral("PolynomFitDialog"));
    setAccessibleName(tr("Polynomial Fit"));
    setSizeGripEnabled(true);
    setMinimumWidth(460);

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent);
    QVBoxLayout *mainLayout = new QVBoxLayout(this);

    d_frame = new XFunctionDialogFrame(QStringLiteral("PolyFit"), app, this, true, true, true);

    QGroupBox *gbSettings = new QGroupBox(tr("Fit Settings"), this);
    gbSettings->setObjectName(QStringLiteral("PolyFitSettingsGroup"));
    QGridLayout *gl = new QGridLayout(gbSettings);
    gl->addWidget(new QLabel(tr("Order (1 - 9, 1 = linear)"), gbSettings), 0, 0);
    boxOrder = new QSpinBox(gbSettings);
    boxOrder->setObjectName(QStringLiteral("PolyFitOrderSpin"));
    boxOrder->setAccessibleName(tr("Polynomial Order"));
    boxOrder->setRange(1, 9);
    boxOrder->setValue(2);
    gl->addWidget(boxOrder, 0, 1);

    gl->addWidget(new QLabel(tr("Color"), gbSettings), 1, 0);
    btnColor = new ColorButton(gbSettings);
    btnColor->setObjectName(QStringLiteral("PolyFitColorBtn"));
    btnColor->setAccessibleName(tr("Curve Color"));
    btnColor->setColor(QColor(Qt::red));
    gl->addWidget(btnColor, 1, 1);

    boxShowFormula = new QCheckBox(tr("Show formula on graph"), gbSettings);
    boxShowFormula->setObjectName(QStringLiteral("PolyFitShowFormulaCheck"));
    boxShowFormula->setAccessibleName(tr("Show formula on graph"));
    boxShowFormula->setChecked(false);
    gl->addWidget(boxShowFormula, 2, 0, 1, 2);

    d_frame->addToLayout(mainLayout, gbSettings);
    boxName = d_frame->curveCombo();
    boxStart = d_frame->fromEdit();
    boxEnd = d_frame->toEdit();

    QHBoxLayout *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    buttonFit = new QPushButton(tr("&Fit"), this);
    buttonFit->setObjectName(QStringLiteral("PolyFitOkBtn"));
    buttonFit->setAccessibleName(tr("Fit"));
    buttonFit->setDefault(true);
    buttonCancel = new QPushButton(tr("&Close"), this);
    buttonCancel->setObjectName(QStringLiteral("PolyFitCancelBtn"));
    buttonCancel->setAccessibleName(tr("Close"));
    btnRow->addWidget(buttonFit);
    btnRow->addWidget(buttonCancel);
    mainLayout->addLayout(btnRow);

    connect(buttonFit, &QPushButton::clicked, this, &PolynomFitDialog::fit);
    connect(buttonCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(d_frame, &XFunctionDialogFrame::themeLoaded, this, &PolynomFitDialog::applySettings);
    connect(d_frame, &XFunctionDialogFrame::themeRequestedForSave, this,
            [this](QVariantMap &out) { out = currentSettings(); });
}

QVariantMap PolynomFitDialog::currentSettings() const
{
    QVariantMap m;
    d_frame->writeCommonTheme(m);
    m.insert(QStringLiteral("order"), boxOrder->value());
    m.insert(QStringLiteral("showFormula"), boxShowFormula->isChecked());
    m.insert(QStringLiteral("color"), btnColor->color().name());
    return m;
}

void PolynomFitDialog::applySettings(const QVariantMap &s)
{
    d_frame->applyCommonTheme(s);
    if (s.contains(QStringLiteral("order")))
        boxOrder->setValue(std::clamp(s.value(QStringLiteral("order")).toInt(), 1, 9));
    if (s.contains(QStringLiteral("showFormula")))
        boxShowFormula->setChecked(s.value(QStringLiteral("showFormula")).toBool());
    if (s.contains(QStringLiteral("color"))) {
        QColor c(s.value(QStringLiteral("color")).toString());
        if (c.isValid())
            btnColor->setColor(c);
    }
}

void PolynomFitDialog::accept()
{
    fit();
}

void PolynomFitDialog::fit()
{
    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent());
    if (!app) {
        QDialog::accept();
        return;
    }

    bool okFrom = false, okTo = false;
    const double start = d_frame->effectiveFrom(&okFrom);
    const double end = d_frame->effectiveTo(&okTo);
    if (!okFrom || !okTo || !(start < end)) {
        QMessageBox::warning(this, tr("Input error"),
                             tr("Please enter valid X limits that satisfy Xmin < Xmax."));
        return;
    }

    const int order = boxOrder->value();
    const bool showLegend = boxShowFormula->isChecked();
    const QColor color = btnColor->color();
    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("PolyFit"), settings);
    const RecalcManager::RecalcMode rMode = d_frame->selectedRecalcMode();

    Graph *g = d_frame->graph();
    Table *srcTbl = d_frame->selectedTable();
    const bool plotCurve = d_frame->plotResultToGraph();
    QScopedValueRollback<bool> logGuard(app->writeFitResultsToLog, d_frame->writeToLog());

    std::unique_ptr<PolynomialFit> fitter;
    QString curveTitle;
    QStringList curvesBefore;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        fitter.reset(new PolynomialFit(app, g, curveTitle, start, end, order, showLegend));
    } else if (srcTbl) {
        fitter.reset(new PolynomialFit(app, static_cast<Graph *>(nullptr), order, showLegend));
        fitter->setDataFromTable(srcTbl, d_frame->selectedXColumnName(),
                                 d_frame->selectedYColumnName(), d_frame->selectedStartRow(),
                                 d_frame->selectedEndRow(), start, end);
    }
    if (!fitter || fitter->error())
        return;

    fitter->setColor(color);
    fitter->suppressCurveOutput(!(plotCurve && g != nullptr));
    fitter->fit();

    if (fitter->error() || fitter->results().empty())
        return;

    Table *outSheet = nullptr;
    const auto outDest = d_frame->outputDestination();
    if (outDest != XFunctionDialogFrame::OutputNone) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl
                : nullptr;
        outSheet = RecalcManager::writeFitResultSheet(
                app, targetBookTbl, QStringLiteral("FitPoly"),
                tr("Polynomial Fit (Order %1)").arg(order), fitter->parameterNames(),
                fitter->results(), fitter->errors(), fitter->rSquare(), fitter->reducedChiSquare(),
                fitter->degreesOfFreedom(), fitter->rss(), g == nullptr);
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        linkParams.insert(QStringLiteral("order"), order);
        linkParams.insert(QStringLiteral("showFormula"), showLegend);
        linkParams.insert(QStringLiteral("xFrom"), start);
        linkParams.insert(QStringLiteral("xTo"), end);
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
                        app, g, srcTbl, curveTitle, outCurveTitle, RecalcManager::OpPolyFit,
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
                    app, nullptr, srcTbl, wsLabel, QString(), RecalcManager::OpPolyFit, linkParams,
                    outSheet, rMode);
            linkRegistered = (linkId > 0);
        }
    }
    if (!linkRegistered && srcTbl && outSheet) {
        RecalcManager::instance(app)->markStaticResultTable(srcTbl, outSheet,
                                                            tr("Polynomial Fit"));
    }

    QDialog::accept();
}

void PolynomFitDialog::setGraph(Graph *g)
{
    graph = g;
    d_src_table = nullptr;
    d_frame->setPlotResultToGraph(g != nullptr);
    d_frame->initializeInput(g, nullptr);
    if (g)
        connect(g, SIGNAL(dataRangeChanged()), this, SLOT(changeDataRange()),
                Qt::UniqueConnection);
}

void PolynomFitDialog::setSourceTable(Table *t)
{
    graph = nullptr;
    d_src_table = t;
    d_frame->setPlotResultToGraph(false);
    d_frame->initializeInput(nullptr, t);
}

void PolynomFitDialog::activateCurve(const QString &curveName)
{
    d_frame->setActiveCurveName(curveName);
}

void PolynomFitDialog::changeDataRange()
{
    if (!graph)
        return;
    double start = 0.0, end = 0.0;
    graph->range(graph->curveIndex(d_frame->selectedCurveName()), start, end);
    if (start < end)
        d_frame->setRangeFromExact(start, end);
}
