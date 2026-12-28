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
#include "core/Project.h"
#include "ApplicationWindow.h"
#include "ColorButton.h"
#include "Graph.h"
#include "Interpolation.h"
#include "RecalcEngine.h"
#include "SafeModalDialog.h"

#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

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
    QPointer<InterpolationDialog> self(this);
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

    const int method = boxMethod->currentData().toInt();
    const int nPts = boxPoints->value();
    const QColor color = btnColor->color();
    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("Interpolate"), settings);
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

    SafeWidgetGuard<Interpolation> interp;
    QString curveTitle;
    QStringList curvesBefore;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        interp.ptr = new Interpolation(appGuard.data(), g.data(), curveTitle, xFrom, xTo, method);
    } else if (srcTbl) {
        interp.ptr = new Interpolation(appGuard.data(), method);
        if (interp.ptr) {
            interp.ptr->setDataFromTable(srcTbl.data(), selectedXCol, selectedYCol, startRow,
                                         endRow, xFrom, xTo);
        }
    }
    if (!self || !appGuard || !interp.ptr || interp.ptr->error())
        return;

    interp.ptr->setMethod(method);
    interp.ptr->setOutputPoints(nPts);
    interp.ptr->setColor(color);
    interp.ptr->setPlotResult(plotCurve && hasGraph);
    if (interp.ptr->error() || !interp.ptr->run())
        return;
    if (!self || !appGuard || !interp.ptr)
        return;

    QPointer<Table> outSheet;
    if (outDest != XFunctionDialogFrame::OutputNone && !interp.ptr->lastOutputX().empty()) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl.data()
                : nullptr;
        const Column *srcX = srcTbl ? srcTbl->column(selectedXCol) : nullptr;
        outSheet = RecalcManager::writeCurveResultSheet(
                appGuard.data(), targetBookTbl, QStringLiteral("Interpolate"), tr("Interpolate"),
                srcX, tr("Interpolated Y"), QString(), interp.ptr->lastOutputX(),
                interp.ptr->lastOutputY(), !hasGraph);
        if (!self || !appGuard)
            return;
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        linkParams.insert(QStringLiteral("method"), method);
        linkParams.insert(QStringLiteral("points"), nPts);
        // An X range left at its default is stored as automatic (N1-05).
        if (d_frame)
            d_frame->writeRangeParams(linkParams, xFrom, xTo, !hasGraph);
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
                const int linkId =
                        RecalcManager::instance(appGuard.data())
                                ->registerLink(appGuard.data(), g.data(), srcTbl.data(), curveTitle,
                                               outCurveTitle, RecalcManager::OpInterpolate,
                                               linkParams, outSheet.data(), rMode);
                linkRegistered = (linkId > 0);
            }
        } else if (!hasGraph && outSheet) {
            const QString wsLabel = QStringLiteral("%1:%2").arg(selectedXCol, selectedYCol);
            const int linkId =
                    RecalcManager::instance(appGuard.data())
                            ->registerLink(appGuard.data(), nullptr, srcTbl.data(), wsLabel,
                                           QString(), RecalcManager::OpInterpolate, linkParams,
                                           outSheet.data(), rMode);
            linkRegistered = (linkId > 0);
        }
        if (!self || !appGuard)
            return;
    }
    if (!linkRegistered && srcTbl && outSheet) {
        RecalcManager::instance(appGuard.data())
                ->markStaticResultTable(srcTbl.data(), outSheet.data(), tr("Interpolate"));
    }

    if (self)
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
