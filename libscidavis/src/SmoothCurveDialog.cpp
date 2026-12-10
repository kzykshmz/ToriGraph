/***************************************************************************
    File                 : SmoothCurveDialog.cpp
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
#include "SmoothCurveDialog.h"
#include "ApplicationWindow.h"
#include "ColorButton.h"
#include "Graph.h"
#include "RecalcEngine.h"
#include "SmoothFilter.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QVBoxLayout>
#include <memory>

SmoothCurveDialog::SmoothCurveDialog(int method, QWidget *parent, Qt::WindowFlags fl)
    : QDialog(parent, fl), smooth_method(method)
{
    setWindowTitle(tr("Smoothing Options"));
    setObjectName(QStringLiteral("SmoothCurveDialog"));
    setAccessibleName(tr("Smoothing Options"));
    setSizeGripEnabled(true);
    setMinimumWidth(470);

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent);
    QVBoxLayout *mainLayout = new QVBoxLayout(this);

    d_frame = new XFunctionDialogFrame(QStringLiteral("Smooth"), app, this, true, true, true);

    QGroupBox *gb1 = new QGroupBox(tr("Smooth Settings"), this);
    gb1->setObjectName(QStringLiteral("SmoothSettingsGroup"));
    QGridLayout *gl1 = new QGridLayout(gb1);

    gl1->addWidget(new QLabel(tr("Method"), gb1), 0, 0);
    boxMethod = new QComboBox(gb1);
    boxMethod->setObjectName(QStringLiteral("SmoothMethodCombo"));
    boxMethod->setAccessibleName(tr("Smooth Method"));
    boxMethod->addItem(tr("Savitzky-Golay"), int(SmoothFilter::SavitzkyGolay));
    boxMethod->addItem(tr("FFT Filter"), int(SmoothFilter::FFT));
    boxMethod->addItem(tr("Moving Window Average"), int(SmoothFilter::Average));
    boxMethod->addItem(tr("LOWESS"), int(SmoothFilter::LOWESS));
    boxMethod->addItem(tr("Whittaker"), int(SmoothFilter::Whittaker));
    boxMethod->addItem(tr("Median Filter"), int(SmoothFilter::Median));
    gl1->addWidget(boxMethod, 0, 1);

    lblOrder = new QLabel(tr("Polynomial Order"), gb1);
    boxOrder = new QSpinBox(gb1);
    boxOrder->setObjectName(QStringLiteral("SmoothOrderSpin"));
    boxOrder->setAccessibleName(tr("Polynomial Order"));
    boxOrder->setRange(0, 9);
    boxOrder->setValue(2);
    gl1->addWidget(lblOrder, 1, 0);
    gl1->addWidget(boxOrder, 1, 1);

    lblPointsLeft = new QLabel(tr("Points of Window"), gb1);
    boxPointsLeft = new QSpinBox(gb1);
    boxPointsLeft->setObjectName(QStringLiteral("SmoothLeftPointsSpin"));
    boxPointsLeft->setAccessibleName(tr("Points of Window"));
    boxPointsLeft->setRange(1, 1000000);
    boxPointsLeft->setValue(method == SmoothFilter::SavitzkyGolay ? 2 : 5);
    gl1->addWidget(lblPointsLeft, 2, 0);
    gl1->addWidget(boxPointsLeft, 2, 1);

    lblPointsRight = new QLabel(tr("Right Points"), gb1);
    boxPointsRight = new QSpinBox(gb1);
    boxPointsRight->setObjectName(QStringLiteral("SmoothRightPointsSpin"));
    boxPointsRight->setAccessibleName(tr("Right Points"));
    boxPointsRight->setRange(0, 1000000);
    boxPointsRight->setValue(2);
    gl1->addWidget(lblPointsRight, 3, 0);
    gl1->addWidget(boxPointsRight, 3, 1);

    lblLowessSpan = new QLabel(tr("Span Fraction"), gb1);
    boxLowessSpan = new QDoubleSpinBox(gb1);
    boxLowessSpan->setObjectName(QStringLiteral("SmoothLowessSpanSpin"));
    boxLowessSpan->setAccessibleName(tr("Span Fraction"));
    boxLowessSpan->setRange(0.01, 1.0);
    boxLowessSpan->setSingleStep(0.05);
    boxLowessSpan->setDecimals(3);
    boxLowessSpan->setValue(0.2);
    gl1->addWidget(lblLowessSpan, 4, 0);
    gl1->addWidget(boxLowessSpan, 4, 1);

    lblWhittakerLambda = new QLabel(tr("Smoothness Lambda"), gb1);
    boxWhittakerLambda = new QDoubleSpinBox(gb1);
    boxWhittakerLambda->setObjectName(QStringLiteral("SmoothWhittakerLambdaSpin"));
    boxWhittakerLambda->setAccessibleName(tr("Smoothness Lambda"));
    boxWhittakerLambda->setRange(0.01, 1e9);
    boxWhittakerLambda->setSingleStep(10.0);
    boxWhittakerLambda->setDecimals(2);
    boxWhittakerLambda->setValue(100.0);
    gl1->addWidget(lblWhittakerLambda, 5, 0);
    gl1->addWidget(boxWhittakerLambda, 5, 1);

    gl1->addWidget(new QLabel(tr("Color"), gb1), 6, 0);
    btnColor = new ColorButton(gb1);
    btnColor->setObjectName(QStringLiteral("SmoothColorBtn"));
    btnColor->setAccessibleName(tr("Curve Color"));
    btnColor->setColor(QColor(Qt::red));
    gl1->addWidget(btnColor, 6, 1);

    d_frame->addToLayout(mainLayout, gb1);
    boxName = d_frame->curveCombo();

    QHBoxLayout *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    btnSmooth = new QPushButton(tr("&Smooth"), this);
    btnSmooth->setObjectName(QStringLiteral("SmoothOkBtn"));
    btnSmooth->setAccessibleName(tr("Smooth"));
    btnSmooth->setDefault(true);
    buttonCancel = new QPushButton(tr("&Close"), this);
    buttonCancel->setObjectName(QStringLiteral("SmoothCancelBtn"));
    buttonCancel->setAccessibleName(tr("Close"));
    btnRow->addWidget(btnSmooth);
    btnRow->addWidget(buttonCancel);
    mainLayout->addLayout(btnRow);

    int initialIdx = boxMethod->findData(method);
    if (initialIdx < 0)
        initialIdx = 0;
    boxMethod->setCurrentIndex(initialIdx);
    updateMethodControls(initialIdx);

    connect(boxMethod, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &SmoothCurveDialog::updateMethodControls);
    connect(btnSmooth, &QPushButton::clicked, this, &SmoothCurveDialog::smooth);
    connect(buttonCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(d_frame, &XFunctionDialogFrame::themeLoaded, this, &SmoothCurveDialog::applySettings);
    connect(d_frame, &XFunctionDialogFrame::themeRequestedForSave, this,
            [this](QVariantMap &out) { out = currentSettings(); });
}

void SmoothCurveDialog::updateMethodControls(int methodIndex)
{
    const int m = boxMethod->itemData(methodIndex).isValid()
            ? boxMethod->itemData(methodIndex).toInt()
            : (methodIndex + 1);
    smooth_method = m;

    const bool isSG = (m == int(SmoothFilter::SavitzkyGolay));
    const bool isWin = (m == int(SmoothFilter::FFT) || m == int(SmoothFilter::Average)
                        || m == int(SmoothFilter::Median));
    const bool isLowess = (m == int(SmoothFilter::LOWESS));
    const bool isWhittaker = (m == int(SmoothFilter::Whittaker));

    lblOrder->setVisible(isSG);
    boxOrder->setVisible(isSG);
    lblPointsLeft->setVisible(isSG || isWin);
    boxPointsLeft->setVisible(isSG || isWin);
    lblPointsRight->setVisible(isSG);
    boxPointsRight->setVisible(isSG);
    lblLowessSpan->setVisible(isLowess);
    boxLowessSpan->setVisible(isLowess);
    lblWhittakerLambda->setVisible(isWhittaker);
    boxWhittakerLambda->setVisible(isWhittaker);

    if (isSG) {
        lblPointsLeft->setText(tr("Left Points"));
        boxPointsLeft->setMinimum(0);
    } else if (isWin) {
        lblPointsLeft->setText(tr("Points of Window"));
        boxPointsLeft->setMinimum(1);
    }
}

QVariantMap SmoothCurveDialog::currentSettings() const
{
    QVariantMap m;
    d_frame->writeCommonTheme(m);
    const int methodId = boxMethod->currentData().toInt();
    m.insert(QStringLiteral("method"), methodId);
    m.insert(QStringLiteral("leftPoints"), boxPointsLeft->value());
    m.insert(QStringLiteral("rightPoints"), boxPointsRight->value());
    m.insert(QStringLiteral("points"), boxPointsLeft->value());
    m.insert(QStringLiteral("polyOrder"), boxOrder->value());
    m.insert(QStringLiteral("lowessSpan"), boxLowessSpan->value());
    m.insert(QStringLiteral("whittakerLambda"), boxWhittakerLambda->value());
    m.insert(QStringLiteral("color"), btnColor->color().name());
    return m;
}

void SmoothCurveDialog::applySettings(const QVariantMap &s)
{
    d_frame->applyCommonTheme(s);
    if (s.contains(QStringLiteral("method"))) {
        int idx = boxMethod->findData(s.value(QStringLiteral("method")).toInt());
        if (idx >= 0) {
            boxMethod->setCurrentIndex(idx);
            updateMethodControls(idx);
        }
    }
    if (s.contains(QStringLiteral("leftPoints")))
        boxPointsLeft->setValue(s.value(QStringLiteral("leftPoints")).toInt());
    else if (s.contains(QStringLiteral("points")))
        boxPointsLeft->setValue(s.value(QStringLiteral("points")).toInt());
    if (s.contains(QStringLiteral("rightPoints")))
        boxPointsRight->setValue(s.value(QStringLiteral("rightPoints")).toInt());
    if (s.contains(QStringLiteral("polyOrder")))
        boxOrder->setValue(s.value(QStringLiteral("polyOrder")).toInt());
    if (s.contains(QStringLiteral("lowessSpan")))
        boxLowessSpan->setValue(s.value(QStringLiteral("lowessSpan")).toDouble());
    if (s.contains(QStringLiteral("whittakerLambda")))
        boxWhittakerLambda->setValue(s.value(QStringLiteral("whittakerLambda")).toDouble());
    if (s.contains(QStringLiteral("color"))) {
        QColor c(s.value(QStringLiteral("color")).toString());
        if (c.isValid())
            btnColor->setColor(c);
    }
}

void SmoothCurveDialog::accept()
{
    smooth();
}

void SmoothCurveDialog::smooth()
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

    const int methodId = boxMethod->currentData().toInt();
    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("Smooth"), settings);
    const RecalcManager::RecalcMode rMode = d_frame->selectedRecalcMode();

    Graph *g = d_frame->graph();
    Table *srcTbl = d_frame->selectedTable();
    const bool plotCurve = d_frame->plotResultToGraph();
    QScopedValueRollback<bool> logGuard(app->writeFitResultsToLog, d_frame->writeToLog());

    std::unique_ptr<SmoothFilter> sf;
    QString curveTitle;
    QStringList curvesBefore;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        sf.reset(new SmoothFilter(app, g, curveTitle, xFrom, xTo, methodId));
    } else if (srcTbl) {
        sf.reset(new SmoothFilter(app, methodId));
        sf->setDataFromTable(srcTbl, d_frame->selectedXColumnName(),
                             d_frame->selectedYColumnName(), d_frame->selectedStartRow(),
                             d_frame->selectedEndRow(), xFrom, xTo);
    }
    if (!sf || sf->error())
        return;

    if (methodId == int(SmoothFilter::SavitzkyGolay)) {
        sf->setSmoothPoints(boxPointsRight->value(), boxPointsLeft->value());
        sf->setPolynomOrder(boxOrder->value());
    } else if (methodId == int(SmoothFilter::LOWESS)) {
        sf->setLowessSpan(boxLowessSpan->value());
    } else if (methodId == int(SmoothFilter::Whittaker)) {
        sf->setWhittakerLambda(boxWhittakerLambda->value());
    } else {
        sf->setSmoothPoints(boxPointsLeft->value(), 0);
    }

    sf->setColor(btnColor->color());
    sf->setPlotResult(plotCurve && g != nullptr);
    if (sf->error() || !sf->run())
        return;

    Table *outSheet = nullptr;
    const auto outDest = d_frame->outputDestination();
    if (outDest != XFunctionDialogFrame::OutputNone && !sf->lastOutputX().empty()) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl
                : nullptr;
        const Column *srcX = srcTbl
                ? srcTbl->column(d_frame->selectedXColumnName())
                : nullptr;
        outSheet = RecalcManager::writeCurveResultSheet(
                app, targetBookTbl, QStringLiteral("Smooth"), tr("Smoothed"), srcX,
                tr("Smoothed Y"), QString(), sf->lastOutputX(), sf->lastOutputY(), g == nullptr);
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        linkParams.insert(QStringLiteral("method"), methodId);
        linkParams.insert(QStringLiteral("points"), boxPointsLeft->value());
        linkParams.insert(QStringLiteral("leftPoints"), boxPointsLeft->value());
        linkParams.insert(QStringLiteral("rightPoints"), boxPointsRight->value());
        linkParams.insert(QStringLiteral("polyOrder"), boxOrder->value());
        linkParams.insert(QStringLiteral("lowessSpan"), boxLowessSpan->value());
        linkParams.insert(QStringLiteral("whittakerLambda"), boxWhittakerLambda->value());
        linkParams.insert(QStringLiteral("color"), btnColor->color().name());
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
                        app, g, srcTbl, curveTitle, outCurveTitle, RecalcManager::OpSmooth,
                        linkParams, outSheet, rMode);
                linkRegistered = (linkId > 0);
            }
        } else if (!g && outSheet) {
            linkParams.insert(QStringLiteral("xCol"), d_frame->selectedXColumnName());
            linkParams.insert(QStringLiteral("yCol"), d_frame->selectedYColumnName());
            linkParams.insert(QStringLiteral("startRow"), d_frame->selectedStartRow());
            linkParams.insert(QStringLiteral("endRow"), d_frame->selectedEndRow());
            linkParams.insert(QStringLiteral("xFrom"), xFrom);
            linkParams.insert(QStringLiteral("xTo"), xTo);
            const QString wsLabel = QStringLiteral("%1:%2")
                                            .arg(d_frame->selectedXColumnName(),
                                                 d_frame->selectedYColumnName());
            const int linkId = RecalcManager::instance(app)->registerLink(
                    app, nullptr, srcTbl, wsLabel, QString(), RecalcManager::OpSmooth, linkParams,
                    outSheet, rMode);
            linkRegistered = (linkId > 0);
        }
    }
    if (!linkRegistered && srcTbl && outSheet) {
        RecalcManager::instance(app)->markStaticResultTable(srcTbl, outSheet, tr("Smooth"));
    }

    QDialog::accept();
}

void SmoothCurveDialog::setGraph(Graph *g)
{
    graph = g;
    d_src_table = nullptr;
    d_frame->setPlotResultToGraph(g != nullptr);
    d_frame->initializeInput(g, nullptr);
}

void SmoothCurveDialog::setSourceTable(Table *t)
{
    graph = nullptr;
    d_src_table = t;
    d_frame->setPlotResultToGraph(false);
    d_frame->initializeInput(nullptr, t);
}

void SmoothCurveDialog::activateCurve(const QString &curveName)
{
    d_frame->setActiveCurveName(curveName);
}
