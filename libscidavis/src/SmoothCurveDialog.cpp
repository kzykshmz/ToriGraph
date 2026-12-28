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
#include "core/Project.h"
#include "ApplicationWindow.h"
#include "ColorButton.h"
#include "Graph.h"
#include "RecalcEngine.h"
#include "SafeModalDialog.h"
#include "SmoothFilter.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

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
    QPointer<SmoothCurveDialog> self(this);
    QPointer<ApplicationWindow> appGuard(qobject_cast<ApplicationWindow *>(parent()));
    if (!appGuard) {
        QDialog::accept();
        return;
    }

    if (!d_frame->checkInput())
        return;
    bool okFrom = false, okTo = false;
    const double xFrom = d_frame->effectiveFrom(&okFrom);
    const double xTo = d_frame->effectiveTo(&okTo);
    if (!okFrom || !okTo || !(xFrom < xTo)) {
        SafeModal::warning(this, tr("Input error"),
                           tr("Please enter valid X limits that satisfy Xmin < Xmax."));
        return;
    }

    const int methodId = boxMethod->currentData().toInt();
    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("Smooth"), settings);
    const ScopedProjectUndoStep oneStep(appGuard->project());
    const RecalcManager::RecalcMode rMode = d_frame->selectedRecalcMode();

    QPointer<Graph> g(d_frame->graph());
    const bool hasGraph = (g != nullptr);
    QPointer<Table> srcTbl(d_frame->selectedTable());
    const bool plotCurve = d_frame->plotResultToGraph();
    const QString selectedXCol = d_frame->selectedXColumnName();
    const QString selectedYCol = d_frame->selectedYColumnName();
    const int startRow = d_frame->selectedStartRow();
    const int endRow = d_frame->selectedEndRow();
    const int leftPts = boxPointsLeft->value();
    const int rightPts = boxPointsRight->value();
    const int polyOrder = boxOrder->value();
    const double lowessSpan = boxLowessSpan->value();
    const double whittakerLambda = boxWhittakerLambda->value();
    const QColor color = btnColor->color();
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

    SafeWidgetGuard<SmoothFilter> sf;
    QString curveTitle;
    QStringList curvesBefore;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        sf.ptr = new SmoothFilter(appGuard.data(), g.data(), curveTitle, xFrom, xTo, methodId);
    } else if (srcTbl) {
        sf.ptr = new SmoothFilter(appGuard.data(), methodId);
        if (sf.ptr) {
            sf.ptr->setDataFromTable(srcTbl.data(), selectedXCol, selectedYCol, startRow, endRow,
                                     xFrom, xTo);
        }
    }
    if (!self || !appGuard || !sf.ptr || sf.ptr->error())
        return;

    if (methodId == int(SmoothFilter::SavitzkyGolay)) {
        // Reset polynom order to 0 before setSmoothPoints so default order=2 never clashes
        // with valid inputs such as (left=0, right=1, order=1) or (left=0, right=0, order=0).
        sf.ptr->setPolynomOrder(0);
        if (!self || !appGuard || !sf.ptr || sf.ptr->error())
            return;
        sf.ptr->setSmoothPoints(rightPts, leftPts);
        if (!self || !appGuard || !sf.ptr || sf.ptr->error())
            return;
        sf.ptr->setPolynomOrder(polyOrder);
        if (!self || !appGuard || !sf.ptr)
            return;
    } else if (methodId == int(SmoothFilter::LOWESS)) {
        sf.ptr->setLowessSpan(lowessSpan);
    } else if (methodId == int(SmoothFilter::Whittaker)) {
        sf.ptr->setWhittakerLambda(whittakerLambda);
    } else {
        sf.ptr->setSmoothPoints(leftPts, 0);
        if (!self || !appGuard || !sf.ptr)
            return;
    }

    sf.ptr->setColor(color);
    sf.ptr->setPlotResult(plotCurve && hasGraph);
    if (sf.ptr->error() || !sf.ptr->run())
        return;
    if (!self || !appGuard || !sf.ptr)
        return;

    QPointer<Table> outSheet;
    if (outDest != XFunctionDialogFrame::OutputNone && !sf.ptr->lastOutputX().empty()) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl.data()
                : nullptr;
        const Column *srcX = srcTbl ? srcTbl->column(selectedXCol) : nullptr;
        outSheet = RecalcManager::writeCurveResultSheet(
                appGuard.data(), targetBookTbl, QStringLiteral("Smooth"), tr("Smoothed"), srcX,
                tr("Smoothed Y"), QString(), sf.ptr->lastOutputX(), sf.ptr->lastOutputY(),
                !hasGraph);
        if (!self || !appGuard)
            return;
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        linkParams.insert(QStringLiteral("method"), methodId);
        linkParams.insert(QStringLiteral("points"), leftPts);
        linkParams.insert(QStringLiteral("leftPoints"), leftPts);
        linkParams.insert(QStringLiteral("rightPoints"), rightPts);
        linkParams.insert(QStringLiteral("polyOrder"), polyOrder);
        linkParams.insert(QStringLiteral("lowessSpan"), lowessSpan);
        linkParams.insert(QStringLiteral("whittakerLambda"), whittakerLambda);
        linkParams.insert(QStringLiteral("color"), color.name());
        // The X range is stored for the graph input too, so that a recalculation smooths the
        // same part of the curve (N1-07); a range left at its default is automatic (N1-05).
        if (d_frame)
            d_frame->writeRangeParams(linkParams, xFrom, xTo, !hasGraph);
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
                                                          RecalcManager::OpSmooth, linkParams,
                                                          outSheet.data(), rMode);
                linkRegistered = (linkId > 0);
            }
        } else if (!hasGraph && outSheet) {
            const QString wsLabel = QStringLiteral("%1:%2").arg(selectedXCol, selectedYCol);
            const int linkId = RecalcManager::instance(appGuard.data())
                                       ->registerLink(appGuard.data(), nullptr, srcTbl.data(),
                                                      wsLabel, QString(), RecalcManager::OpSmooth,
                                                      linkParams, outSheet.data(), rMode);
            linkRegistered = (linkId > 0);
        }
        if (!self || !appGuard)
            return;
    }
    if (!linkRegistered && srcTbl && outSheet) {
        RecalcManager::instance(appGuard.data())
                ->markStaticResultTable(srcTbl.data(), outSheet.data(), tr("Smooth"));
    }

    if (self)
        QDialog::accept();
}

void SmoothCurveDialog::setGraph(Graph *g)
{
    if (g)
        connect(g, &QObject::destroyed, this, &QWidget::close);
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
