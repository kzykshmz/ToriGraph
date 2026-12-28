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
#include "MultiLayer.h"
#include "core/Project.h"
#include "ApplicationWindow.h"
#include "ColorButton.h"
#include "Graph.h"
#include "PolynomialFit.h"
#include "RecalcEngine.h"
#include "SafeModalDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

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
    QPointer<PolynomFitDialog> self(this);
    QPointer<ApplicationWindow> appGuard(qobject_cast<ApplicationWindow *>(parent()));
    if (!appGuard) {
        QDialog::accept();
        return;
    }

    if (!d_frame->checkInput())
        return;
    bool okFrom = false, okTo = false;
    const double start = d_frame->effectiveFrom(&okFrom);
    const double end = d_frame->effectiveTo(&okTo);
    if (!okFrom || !okTo || !(start < end)) {
        SafeModal::warning(this, tr("Input error"),
                           tr("Please enter valid X limits that satisfy Xmin < Xmax."));
        return;
    }

    const int order = boxOrder->value();
    const bool showLegend = boxShowFormula->isChecked();
    const QColor color = btnColor->color();
    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("PolyFit"), settings);
    QPointer<Graph> g(d_frame->graph());
    // The step of the graph comes after (is undone before) the one of the result sheet.
    const ScopedMultiLayerUndoStep graphStep(g ? g->multiLayerParent() : nullptr, tr("Fit Curve"));
    const ScopedProjectUndoStep oneStep(appGuard->project());
    const RecalcManager::RecalcMode rMode = d_frame->selectedRecalcMode();

    const bool hasGraph = (g != nullptr);
    QPointer<Table> srcTbl(d_frame->selectedTable());
    const bool plotCurve = d_frame->plotResultToGraph();
    const QString selectedXCol = d_frame->selectedXColumnName();
    const QString selectedYCol = d_frame->selectedYColumnName();
    const int startRow = d_frame->selectedStartRow();
    const int endRow = d_frame->selectedEndRow();
    const auto outDest = d_frame->outputDestination();

    struct LogFlagGuard
    {
        QPointer<ApplicationWindow> app;
        bool saved = false;
        LogFlagGuard(ApplicationWindow *a, bool val) : app(a)
        {
            if (app) {
                saved = app->writeFitResultsToLog;
                app->writeFitResultsToLog = val;
            }
        }
        ~LogFlagGuard()
        {
            if (app)
                app->writeFitResultsToLog = saved;
        }
    } logGuard(appGuard.data(), d_frame->writeToLog());

    SafeWidgetGuard<PolynomialFit> fitter;
    QString curveTitle;
    QStringList curvesBefore;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        fitter.ptr = new PolynomialFit(appGuard.data(), g.data(), curveTitle, start, end, order,
                                       showLegend);
    } else if (srcTbl) {
        fitter.ptr = new PolynomialFit(appGuard.data(), static_cast<Graph *>(nullptr), order,
                                       showLegend);
        if (fitter.ptr) {
            fitter.ptr->setDataFromTable(srcTbl.data(), selectedXCol, selectedYCol, startRow,
                                         endRow, start, end);
        }
    }
    if (!self || !appGuard || !fitter.ptr || fitter.ptr->error())
        return;

    fitter.ptr->setColor(color);
    fitter.ptr->suppressCurveOutput(!(plotCurve && hasGraph));
    fitter.ptr->scaleErrors(appGuard->fit_scale_errors);
    fitter.ptr->generateFunction(appGuard->generateUniformFitPoints, appGuard->fitPoints);
    const QVariantMap fitSettings = fitter.ptr->settings(false);
    const QVector<int> textsBefore = g ? g->textMarkerKeys() : QVector<int>();
    fitter.ptr->fit();

    if (!self || !appGuard || !fitter.ptr || fitter.ptr->error() || fitter.ptr->results().empty())
        return;

    QPointer<Table> outSheet;
    if (outDest != XFunctionDialogFrame::OutputNone) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl.data()
                : nullptr;
        outSheet = RecalcManager::writeFitResultSheet(
                appGuard.data(), targetBookTbl, QStringLiteral("FitPoly"),
                tr("Polynomial Fit (Order %1)").arg(order), fitter.ptr->parameterNames(),
                fitter.ptr->results(), fitter.ptr->errors(), fitter.ptr->rSquare(),
                fitter.ptr->reducedChiSquare(), fitter.ptr->degreesOfFreedom(), fitter.ptr->rss(),
                !hasGraph);
        if (!self || !appGuard)
            return;
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        linkParams.insert(QStringLiteral("order"), order);
        linkParams.insert(QStringLiteral("showFormula"), showLegend);
        linkParams.insert(QStringLiteral("fit"), fitSettings);
        linkParams.insert(QStringLiteral("legendText"),
                          appGuard->pasteFitResultsToPlot ? QStringLiteral("details")
                                                          : QStringLiteral("formula"));
        // An X range left at its default is stored as automatic (N1-05).
        if (d_frame)
            d_frame->writeRangeParams(linkParams, start, end, !hasGraph);
        linkParams.insert(QStringLiteral("color"), color.name());
        if (hasGraph && g && !curveTitle.isEmpty()) {
            const QStringList curvesAfter = g->curvesList();
            QString outCurveTitle;
            for (int i = curvesAfter.size() - 1; i >= 0; --i) {
                if (!curvesBefore.contains(curvesAfter[i])) {
                    outCurveTitle = curvesAfter[i];
                    break;
                }
            }
            if (!outCurveTitle.isEmpty()) {
                const int linkId = RecalcManager::instance(appGuard.data())
                                           ->registerLink(appGuard.data(), g.data(), srcTbl.data(),
                                                          curveTitle, outCurveTitle,
                                                          RecalcManager::OpPolyFit, linkParams,
                                                          outSheet.data(), rMode);
                linkRegistered = (linkId > 0);
                // the equation the fit wrote on the graph
                for (int key : g->textMarkerKeys()) {
                    if (linkRegistered && !textsBefore.contains(key))
                        RecalcManager::instance(appGuard.data())
                                ->setLinkSummaryMarkerId(linkId, key);
                }
            }
        } else if (!hasGraph && outSheet) {
            const QString wsLabel = QStringLiteral("%1:%2").arg(selectedXCol, selectedYCol);
            const int linkId = RecalcManager::instance(appGuard.data())
                                       ->registerLink(appGuard.data(), nullptr, srcTbl.data(),
                                                      wsLabel, QString(), RecalcManager::OpPolyFit,
                                                      linkParams, outSheet.data(), rMode);
            linkRegistered = (linkId > 0);
        }
        if (!self || !appGuard)
            return;
    }
    if (!linkRegistered && srcTbl && outSheet) {
        RecalcManager::instance(appGuard.data())
                ->markStaticResultTable(srcTbl.data(), outSheet.data(), tr("Polynomial Fit"));
    }

    if (self)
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
