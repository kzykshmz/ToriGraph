/***************************************************************************
    File                 : RecalcEngine.cpp
    Project              : ToriGraph (SciDAVis OriginPro 2021 Parity)
    Description          : OriginPro Dynamic Recalculation Engine ("Green Lock"),
                           Batch Repeat for All Curves, and Dialog Theme Manager
 ***************************************************************************/
#include "RecalcEngine.h"

#include "AdvancedSignalProc.h"
#include "ApplicationWindow.h"
#include "ApplicationWindow_Internal.h"
#include "CurveMathTools.h"
#include "Differentiation.h"
#include "ExponentialFit.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "I18nJapanese.h"
#include "Integration.h"
#include "Interpolation.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "MultiPeakFit.h"
#include "MyParser.h"
#include "NonLinearFit.h"
#include "PiecewiseAndRobustFit.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "PolynomialFit.h"
#include "SafeModalDialog.h"
#include "SigmoidalFit.h"
#include "SmoothFilter.h"
#include "Table.h"
#include "Workbook.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "core/datatypes/DateTime2StringFilter.h"
#include "core/datatypes/NumericDateTimeBaseFilter.h"
#include "core/datatypes/Double2StringFilter.h"
#include "table/future_Table.h"

#include <qwt_plot_canvas.h>
#include <qwt_plot_curve.h>
#include <qwt_scale_div.h>
#include <qwt_scale_engine.h>

#include <QApplication>
#include <QByteArray>
#include <QCheckBox>
#include <QComboBox>
#include <QDataStream>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHash>
#include <QSet>
#include <QIODevice>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QScopedValueRollback>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <numeric>
#include <vector>

namespace {

//! Property of a worksheet: RecalcManager::dataSequence() of its last change.
const char kDataSeqProperty[] = "torigraph_data_sequence";

// Strict lookup: returns the title of the curve that curveTitle refers to, or an empty string if
// there is none. It never re-binds to an unrelated curve (selected / first curve), because a link
// that silently switched its source would overwrite the output with the wrong data.
QString resolveGraphCurveTitle(Graph *g, const QString &curveTitle)
{
    if (!g || curveTitle.isEmpty() || g->curves() <= 0)
        return QString();
    if (g->curve(curveTitle))
        return curveTitle;

    QStringList caseMatches;
    QStringList suffixMatches;
    for (int i = 0; i < g->curves(); ++i) {
        QwtPlotCurve *c = g->curve(i);
        if (!c)
            continue;
        const QString t = c->title().text();
        if (t.compare(curveTitle, Qt::CaseInsensitive) == 0)
            caseMatches.append(t);
        else if (t.endsWith(QLatin1Char('_') + curveTitle, Qt::CaseInsensitive))
            suffixMatches.append(t);
    }
    // Ambiguous matches are treated as "not found".
    if (caseMatches.size() == 1)
        return caseMatches.first();
    if (caseMatches.isEmpty() && suffixMatches.size() == 1)
        return suffixMatches.first();
    return QString();
}

// Used only when a link is registered. An empty request means "the curve the user is working
// on" (selected curve, then the first analysable curve). A non-empty request must resolve
// strictly.
QString resolveCurveForRegistration(Graph *g, const QString &curveTitle)
{
    if (!g)
        return QString();
    if (!curveTitle.isEmpty())
        return resolveGraphCurveTitle(g, curveTitle);
    const QString sel = g->selectedCurveTitle();
    if (!sel.isEmpty() && g->curve(sel))
        return sel;
    const QStringList analysable = g->analysableCurvesList();
    if (!analysable.isEmpty())
        return analysable.first();
    return QString();
}

int indexOfCurvePtr(Graph *g, const QwtPlotCurve *c)
{
    if (!g || !c)
        return -1;
    for (int i = 0; i < g->curves(); ++i) {
        if (g->curve(i) == c)
            return i;
    }
    return -1;
}

// Rewrites a stored curve title after a table / column rename. The mapper returns the renamed
// title or an empty string if the title does not follow the renamed pattern. The rewrite is only
// applied when the curve is backed by one of ownerTableNames (so that "A_B_Y" of table "A_B" is
// not confused with column "B_Y" of table "A").
bool rewriteTitleRef(Graph *g, QString &title,
                     const std::function<QString(const QString &)> &mapper,
                     const QStringList &ownerTableNames, Table *knownOwner)
{
    if (title.isEmpty())
        return false;
    QString cand = mapper(title);
    const QString name = cand.isEmpty() ? title : cand;
    const int bracket = name.lastIndexOf(QLatin1String(" ["));
    if (bracket > 0 && name.endsWith(QLatin1Char(']'))) { // "Y column [X column]", see curveName()
        auto mapped = [&](const QString &col) {
            const QString m = mapper(col);
            return m.isEmpty() ? col : m;
        };
        QStringList x =
                name.mid(bracket + 2, name.size() - bracket - 3).split(QStringLiteral(", "));
        x[0] = mapped(x[0]);
        cand = (cand.isEmpty() ? mapped(name.left(bracket)) : name.left(bracket))
                + QStringLiteral(" [") + x.join(QStringLiteral(", ")) + QLatin1Char(']');
    }
    if (cand.isEmpty() || cand == title)
        return false;
    if (g) {
        if (QwtPlotCurve *c = g->curve(title)) {
            auto *dc = dynamic_cast<DataCurve *>(c);
            if (dc && dc->table() && ownerTableNames.contains(dc->table()->name())) {
                title = cand;
                return true;
            }
            return false;
        }
        if (g->curve(cand)) { // the graph has already renamed the curve
            title = cand;
            return true;
        }
    }
    if (knownOwner && ownerTableNames.contains(knownOwner->name())) {
        title = cand;
        return true;
    }
    return false;
}

QwtPlotCurve *createNormalizedCurveOnGraph(ApplicationWindow *app, Graph *g,
                                           const QString &srcCurveTitle,
                                           const QVariantMap &params)
{
    if (!app || !g)
        return nullptr;
    QwtPlotCurve *src = g->curve(srcCurveTitle);
    if (!src || src->dataSize() < 2)
        return nullptr;

    const int rawN = src->dataSize();
    auto *dcSrc = dynamic_cast<DataCurve *>(src);
    Column *xMaskCol = nullptr;
    Column *yMaskCol = nullptr;
    if (dcSrc && dcSrc->table()) {
        int xi = dcSrc->table()->colIndex(dcSrc->xColumnName());
        int yi = dcSrc->table()->colIndex(dcSrc->yColumnName());
        if (xi >= 0)
            xMaskCol = dcSrc->table()->column(xi);
        if (yi >= 0)
            yMaskCol = dcSrc->table()->column(yi);
    }

    std::vector<double> xs;
    std::vector<double> ys;
    xs.reserve(static_cast<size_t>(rawN));
    ys.reserve(static_cast<size_t>(rawN));
    for (int i = 0; i < rawN; ++i) {
        if (dcSrc) {
            int row = dcSrc->tableRow(i);
            if (row >= 0
                && ((xMaskCol && xMaskCol->isMasked(row))
                    || (yMaskCol && yMaskCol->isMasked(row))))
                continue;
        }
        const QPointF p = PlotCurve::dataPoint(src, i);
        if (std::isfinite(p.x()) && std::isfinite(p.y())) {
            xs.push_back(p.x());
            ys.push_back(p.y());
        }
    }
    const int n = static_cast<int>(xs.size());
    if (n < 2)
        return nullptr;

    // Keep the original point order: round-trip data (hysteresis loops, CV scans) must not be
    // redrawn as a zigzag. The normalisation kernel is shared with the Normalize dialog, and
    // its unit-area mode takes the trapezoidal area from an X-sorted copy, so both give the
    // same values for every mode.

    // Modes: 0 = Range [0, 1], 1 = Max = 1, 2 = Z-Score, 3 = Unit Area, 4 = Range [-1, 1]
    int mode = params.value(QStringLiteral("mode"), 0).toInt();
    QString modeStr = params.value(QStringLiteral("method")).toString().trimmed().toLower();
    if (modeStr == QStringLiteral("max"))
        mode = 1;
    else if (modeStr == QStringLiteral("zscore"))
        mode = 2;
    else if (modeStr == QStringLiteral("unitarea") || modeStr == QStringLiteral("area"))
        mode = 3;

    CurveMathTools::NormMode cmMode = CurveMathTools::Range0To1;
    switch (mode) {
    case 1:
        cmMode = CurveMathTools::DivideByMax;
        break;
    case 2:
        cmMode = CurveMathTools::ZScore;
        break;
    case 3:
        cmMode = CurveMathTools::UnitArea;
        break;
    case 4:
        cmMode = CurveMathTools::RangeMinus1To1;
        break;
    default:
        cmMode = CurveMathTools::Range0To1;
        break;
    }
    std::vector<double> yn = CurveMathTools::normalizeValues(xs, ys, cmMode);
    const bool anyFinite = std::any_of(yn.begin(), yn.end(),
                                       [](double v) { return std::isfinite(v); });
    if (!anyFinite)
        return nullptr;

    QString tblName = app->generateUniqueName(QStringLiteral("Norm"));
    Column *colX = new Column(QStringLiteral("1"), SciDAVis::ColumnMode::Numeric);
    Column *colY = new Column(QStringLiteral("Norm"), SciDAVis::ColumnMode::Numeric);
    colX->setPlotDesignation(SciDAVis::X);
    colY->setPlotDesignation(SciDAVis::Y);
    for (int i = 0; i < n; ++i) {
        colX->setValueAt(i, xs[static_cast<size_t>(i)]);
        colY->setValueAt(i, yn[static_cast<size_t>(i)]);
    }

    Table *t = app->newHiddenTable(tblName,
                                   QObject::tr("Normalized ") + srcCurveTitle,
                                   QList<Column *>() << colX << colY);
    if (!t)
        return nullptr;

    DataCurve *dc = new DataCurve(t, tblName + "_" + colX->name(), tblName + "_" + colY->name());
    dc->setData(xs.data(), yn.data(), n);
    dc->setPen(QPen(QColor(25, 130, 75), 2));
    // 元の曲線と同じ軸に付ける（右軸の曲線の正規化が左軸に付いて左軸を広げないように）。
    dc->setAxis(src->xAxis(), src->yAxis());
    dc->followStackTransform(src, false);
    g->insertPlotItem(dc, Graph::Line);
    g->updatePlot();
    return dc;
}

bool hasStaleMarker(const QString &label)
{
    static const QRegularExpression kStaleRx(
            QStringLiteral("\\[Stale(?:\\s*-\\s*[^\\]]*)?\\]"),
            QRegularExpression::CaseInsensitiveOption);
    return kStaleRx.match(label).hasMatch();
}

QString stripStaleMarker(const QString &label)
{
    static const QRegularExpression kStaleStripRx(
            QStringLiteral("\\s*\\[Stale(?:\\s*-\\s*[^\\]]*)?\\]"),
            QRegularExpression::CaseInsensitiveOption);
    QString out = label;
    out.remove(kStaleStripRx);
    return out.trimmed();
}

void clearStaleMarker(Table *tbl)
{
    if (!tbl)
        return;
    tbl->setProperty("torigraph_recalc_stale", false);
    const QString lbl = tbl->windowLabel();
    if (!lbl.isEmpty() && hasStaleMarker(lbl))
        tbl->setWindowLabel(stripStaleMarker(lbl));
}

void updateFitSummaryTable(Table *resultTable, const QStringList &names,
                           const std::vector<double> &vals, const std::vector<double> &errs,
                           double r2, double chi2dof = std::numeric_limits<double>::quiet_NaN(),
                           int dof = -1, double rss = std::numeric_limits<double>::quiet_NaN())
{
    if (!resultTable || vals.empty())
        return;
    const int p = static_cast<int>(vals.size());
    if (resultTable->numRows() < p)
        resultTable->setNumRows(p);
    if (resultTable->numCols() < 2)
        resultTable->setNumCols(3);

    // Parameter rows (R3C-01): a row is written by position only when its label is the name of
    // the parameter (or the row is still empty). Otherwise the row carrying that name is looked
    // up; a parameter whose row the user removed is not written at all. This keeps a row the
    // user inserted above the parameters, and the R^2 row that moved up after a parameter row
    // was deleted, out of reach (same rule as the statistic rows below).
    Column *paramLblCol = (resultTable->column(0)
                           && resultTable->column(0)->columnMode() == SciDAVis::ColumnMode::Text)
            ? resultTable->column(0)
            : nullptr;

    // Sheets written by writeFitResultSheet() have a fixed layout: the p parameters, then
    // R^2, reduced chi^2, RSS and the degrees of freedom. The layout counts as untouched when
    // the sheet still has that many rows and the four statistic rows still carry their labels,
    // in English, in the current language or in Japanese (the labels are translated in the
    // Japanese GUI, N1-04). A sheet whose rows were moved by the user (a row inserted above R^2,
    // R2C-03; a parameter row inserted or deleted, R3C-01) fails this check.
    auto labelIs = [](const QString &lbl, const char *en) {
        const QString t = lbl.trimmed();
        if (t.isEmpty())
            return false;
        const QString enStr = QString::fromLatin1(en);
        if (t.compare(enStr, Qt::CaseInsensitive) == 0
            || t.compare(QObject::tr(en), Qt::CaseInsensitive) == 0)
            return true;
        const QString ja = ToriGraphFullJapaneseTranslator::lookupJapanese(enStr);
        return !ja.isEmpty() && t.compare(ja, Qt::CaseInsensitive) == 0;
    };
    auto isR2Label = [](const QString &lbl) {
        return lbl.contains(QStringLiteral("R^2"), Qt::CaseInsensitive);
    };
    const QVariant layoutParams = resultTable->property("torigraph_fit_summary_params");
    const bool ownLayout = layoutParams.isValid() && layoutParams.toInt() == p;
    const bool layoutKnown = (ownLayout && resultTable->numRows() >= p + 4)
            // A sheet read back from a project file has lost the property.
            || resultTable->numRows() == p + 4;
    const bool fixedLayout = paramLblCol && layoutKnown && isR2Label(paramLblCol->textAt(p))
            && labelIs(paramLblCol->textAt(p + 1), "Reduced Chi^2")
            && labelIs(paramLblCol->textAt(p + 2), "RSS")
            && labelIs(paramLblCol->textAt(p + 3), "Degrees of freedom");
    // No row was deleted (the sheet still has all p + 4 rows, layoutKnown for the parameters):
    // a value that finds no row here sits under a label the user rewrote, so the sheet is
    // flagged as stale below (R4C-01). With fewer rows the user removed a row on purpose and
    // the missing value is not flagged.
    const bool allRowsPresent = resultTable->numRows() >= p + 4;
    bool staleRows = false;

    QSet<int> paramRows;
    QSet<QString> paramNameSet;
    for (int i = 0; i < p; ++i) {
        const QString nm = (i < names.size()) ? names[i] : QStringLiteral("p%1").arg(i + 1);
        paramNameSet.insert(nm.trimmed());
        int row = -1;
        if (!paramLblCol) {
            // No label column to check against: legacy behaviour, by position.
            row = i;
        } else {
            const QString lbl = paramLblCol->textAt(i).trimmed();
            const bool emptyRow = lbl.isEmpty()
                    && (!resultTable->column(1) || resultTable->column(1)->isInvalid(i));
            if (!paramRows.contains(i) && lbl == nm.trimmed()) {
                row = i;
            } else {
                for (int r = 0; r < resultTable->numRows(); ++r) {
                    if (!paramRows.contains(r) && paramLblCol->textAt(r).trimmed() == nm.trimmed()) {
                        row = r;
                        break;
                    }
                }
                // A row added for a new parameter (the sheet was shorter) is still empty.
                if (row < 0 && emptyRow && !paramRows.contains(i))
                    row = i;
                // R4C-01: on an untouched layout a parameter row the user relabelled (A ->
                // "slope" in Japanese) is still the row of parameter i: write it by position and keep the
                // user's label. The rows of a moved layout are never written by position.
                // When the user rewrote the statistic labels as well, the layout can no longer
                // be told apart from one moved by an insert/delete, so the relabelled row is
                // left alone and the sheet is flagged as stale instead.
                if (row < 0 && fixedLayout && !paramRows.contains(i))
                    row = i;
            }
        }
        if (row < 0) {
            if (paramLblCol && layoutKnown)
                staleRows = true;
            continue;
        }
        paramRows.insert(row);
        if (paramLblCol && paramLblCol->textAt(row).trimmed().isEmpty())
            paramLblCol->setTextAt(row, nm);
        if (resultTable->column(1)
            && resultTable->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric) {
            resultTable->column(1)->setValueAt(row, vals[static_cast<size_t>(i)]);
        }
        if (resultTable->numCols() >= 3 && resultTable->column(2)
            && resultTable->column(2)->columnMode() == SciDAVis::ColumnMode::Numeric
            && i < static_cast<int>(errs.size())) {
            resultTable->column(2)->setValueAt(row, errs[static_cast<size_t>(i)]);
        }
    }
    if (resultTable->column(0)
        && resultTable->column(0)->columnMode() == SciDAVis::ColumnMode::Text
        && resultTable->column(1)
        && resultTable->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric) {
        // The statistic rows are written by position only on an untouched layout (fixedLayout
        // above). A sheet whose rows were moved by the user (a row inserted above R^2, R2C-03)
        // falls back to the search by label, so no value lands in a row the user typed.
        Column *lblCol = resultTable->column(0);
        Column *valCol = resultTable->column(1);
        auto setOrInvalid = [&](int row, double v) {
            if (std::isfinite(v))
                valCol->setValueAt(row, v);
            else
                valCol->setInvalid(row, true);
        };
        if (fixedLayout) {
            setOrInvalid(p, r2);
            setOrInvalid(p + 1, chi2dof);
            setOrInvalid(p + 2, rss);
            if (dof >= 0)
                valCol->setValueAt(p + 3, double(dof));
        } else {
            // Search by label over the whole sheet (a deleted parameter row moves R^2 above row
            // p, R3C-01), skipping the parameter rows found above.
            int r2Row = -1;
            bool chi2Found = false, rssFound = false, dofFound = false;
            for (int r = 0; r < resultTable->numRows(); ++r) {
                if (paramRows.contains(r) || paramNameSet.contains(lblCol->textAt(r).trimmed()))
                    continue;
                const QString lbl = lblCol->textAt(r);
                if (labelIs(lbl, "Reduced Chi^2")
                    || lbl.contains(QStringLiteral("Chi^2"), Qt::CaseInsensitive)) {
                    chi2Found = true;
                    if (std::isfinite(chi2dof))
                        valCol->setValueAt(r, chi2dof);
                } else if (labelIs(lbl, "RSS")
                           || lbl.contains(QStringLiteral("Residual Sum"), Qt::CaseInsensitive)) {
                    rssFound = true;
                    if (std::isfinite(rss))
                        valCol->setValueAt(r, rss);
                } else if (labelIs(lbl, "Degrees of freedom")
                           || lbl.contains(QStringLiteral("Degrees of Freedom"),
                                           Qt::CaseInsensitive)
                           || lbl.trimmed().compare(QStringLiteral("DOF"), Qt::CaseInsensitive)
                                   == 0) {
                    dofFound = true;
                    if (dof >= 0)
                        valCol->setValueAt(r, double(dof));
                } else if (r2Row < 0 && isR2Label(lbl)) {
                    r2Row = r;
                    valCol->setValueAt(r, r2);
                }
            }
            // A sheet without any R^2 row: the row right after the parameters takes it, but
            // only when the user left that row empty.
            if (r2Row < 0 && p < resultTable->numRows() && !paramRows.contains(p)
                && lblCol->textAt(p).trimmed().isEmpty() && valCol->isInvalid(p)) {
                lblCol->setTextAt(p, QObject::tr("R^2 (COD)"));
                valCol->setValueAt(p, r2);
                r2Row = p;
            }
            // R4C-01: a sheet of ours (the layout property is set) that still has all its rows
            // but whose statistic labels were rewritten by the user: the values found no row,
            // so they are stale. Sheets of other layouts may simply lack a statistic row and
            // are not flagged.
            if (ownLayout && allRowsPresent
                && (r2Row < 0 || (!chi2Found && std::isfinite(chi2dof))
                    || (!rssFound && std::isfinite(rss)) || (!dofFound && dof >= 0)))
                staleRows = true;
        }
    }

    // R4C-01: some values found no row although no row was deleted (the user rewrote their
    // labels and the layout could not be confirmed). Flag the sheet like a static result whose
    // source changed, instead of keeping the old values silently. Every recalculation clears
    // the flag first (clearStaleMarker), so it goes away once all values land again.
    if (staleRows) {
        resultTable->setProperty("torigraph_recalc_stale", true);
        const QString lbl = resultTable->windowLabel();
        if (!hasStaleMarker(lbl)) {
            resultTable->setWindowLabel(lbl.isEmpty() ? QStringLiteral("[Stale]")
                                                      : QStringLiteral("%1 [Stale]").arg(lbl));
        }
    }
}

// ============================================================================
// Persistent + In-Memory Theme Store for DialogThemeManager
// ============================================================================

QMap<QString, QMap<QString, QVariantMap>> &themeMemoryCache()
{
    static QMap<QString, QMap<QString, QVariantMap>> s_cache;
    static bool s_loaded = false;
    if (!s_loaded) {
        s_loaded = true;
        QSettings &settings = ApplicationWindow::getSettings();
        settings.beginGroup(QStringLiteral("OriginProDialogThemes"));
        const QStringList toolGroups = settings.childGroups();
        for (const QString &encTool : toolGroups) {
            const QString toolId = QUrl::fromPercentEncoding(encTool.toUtf8());
            settings.beginGroup(encTool);
            const QStringList keys = settings.childKeys();
            for (const QString &encName : keys) {
                const QString themeName = QUrl::fromPercentEncoding(encName.toUtf8());
                QByteArray raw = settings.value(encName).toByteArray();
                if (!raw.isEmpty()) {
                    QDataStream ds(&raw, QIODevice::ReadOnly);
                    ds.setVersion(QDataStream::Qt_5_12);
                    QVariantMap map;
                    ds >> map;
                    if (ds.status() == QDataStream::Ok)
                        s_cache[toolId][themeName] = map;
                }
            }
            settings.endGroup();
        }
        settings.endGroup();
    }
    return s_cache;
}

struct RecalcManagerRegistry
{
    RecalcManager *defaultMgr = nullptr;
    QHash<ApplicationWindow *, RecalcManager *> perWindow;
};

RecalcManagerRegistry &recalcRegistry()
{
    static RecalcManagerRegistry s_registry;
    return s_registry;
}

void finalizeRecalcGraphLayout(Graph *g, Legend *sumMrk, bool hasUserSummaryOrigin,
                               const QPoint &userSummaryOrigin)
{
    if (!g || !g->plotWidget())
        return;
    Plot *pw = g->plotWidget();
    const CanvasPaintPause noPaint(pw);
    Legend *mainLeg = (g->isLegendVisible() && g->legend()) ? g->legend() : nullptr;
    const QVariant legAnchorVar = pw->property("_toriLegendAnchor");
    const bool canAutoPlaceLegend = pw->canvas() && mainLeg
            && !g->isPiePlot() && !g->isTernaryPlot() && !g->isPolarPlot()
            && !g->isPoleFigurePlot()
            && pw->property("_outsideRightMargin").toInt() <= 0
            && legAnchorVar.isValid()
            && legAnchorVar.toInt() == int(Graph::LegendAutoAvoidData);

    auto legendNeedsHeal = [&](const Legend *excludeBox) -> bool {
        if (!canAutoPlaceLegend || !pw->canvas() || !mainLeg || !mainLeg->isVisible())
            return false;
        const QRect cRect = pw->canvas()->rect();
        if (cRect.width() < 20 || cRect.height() < 20)
            return false;
        const QRect lRect = mainLeg->rect();
        const int trailPad =
                (mainLeg->frameStyle() == Legend::None && mainLeg->numColumns() <= 1)
                ? qRound(15.0 * qMax(0.25, pw->displayFontScale()))
                : 0;
        if (lRect.left() < -1 || lRect.top() < -1 || (lRect.right() - trailPad) > cRect.width() + 1
            || lRect.bottom() > cRect.height() + 1) {
            return true;
        }
        if (excludeBox && excludeBox->isVisible() && excludeBox != mainLeg
            && lRect.intersects(excludeBox->rect())) {
            return true;
        }
        return g->countRectCurveOverlapSamples(lRect, 0) > 0;
    };

    auto healAutoLegend = [&](Legend *tempHideBox, Legend *avoidBox) -> bool {
        if (!canAutoPlaceLegend || !pw->canvas() || !mainLeg)
            return false;
        const bool wasBoxVis = tempHideBox ? tempHideBox->isVisible() : false;
        if (tempHideBox)
            tempHideBox->setVisible(false);

        const QwtScaleDiv *yBefore = pw->axisScaleDiv(QwtPlot::yLeft);
        const double yLoBefore = yBefore ? yBefore->lowerBound() : 0.0;
        const double yHiBefore = yBefore ? yBefore->upperBound() : 0.0;

        g->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 10);
        g->replot();

        int hits = g->countRectCurveOverlapSamples(mainLeg->rect(), 0);
        if (hits == 0 && avoidBox && avoidBox->isVisible() && avoidBox != mainLeg
            && mainLeg->rect().intersects(avoidBox->rect())) {
            hits = 1;
        }
        for (int hp = 0; hp < 2 && hits > 0 && !g->isAxisUserLocked(QwtPlot::yLeft)
                         && !g->isAxisRangeUserFixed(QwtPlot::yLeft);
             ++hp) {
            const QwtScaleDiv *ysd = pw->axisScaleDiv(QwtPlot::yLeft);
            if (!ysd || Plot::isLog10ScaleEngine(pw->axisScaleEngine(QwtPlot::yLeft))
                || !(ysd->lowerBound() < ysd->upperBound())) {
                break;
            }
            const double span = ysd->upperBound() - ysd->lowerBound();
            if (!std::isfinite(span) || span <= 0.0)
                break;
            const QwtValueList mTicks = ysd->ticks(QwtScaleDiv::MajorTick);
            const double yStep = (mTicks.size() >= 2) ? std::fabs(mTicks[1] - mTicks[0]) : 0.0;
            double newHi = ysd->upperBound() + 0.32 * span;
            if (yStep > 0.0 && std::isfinite(yStep))
                newHi = std::ceil((newHi - 1e-9 * yStep) / yStep) * yStep;
            const bool wasLocked = g->isAxisUserLocked(QwtPlot::yLeft);
            g->setScale(QwtPlot::yLeft, ysd->lowerBound(), newHi, 0.0,
                        std::max(4, pw->axisMaxMajor(QwtPlot::yLeft)), 1, 0, false);
            g->setAxisUserLocked(QwtPlot::yLeft, wasLocked);
            if (pw->axisEnabled(QwtPlot::yRight))
                g->updateSecondaryAxis(QwtPlot::yRight);
            g->syncChildLinkedLayers();
            g->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 10);
            g->replot();
            hits = g->countRectCurveOverlapSamples(mainLeg->rect(), 0);
            if (hits == 0 && avoidBox && avoidBox->isVisible() && avoidBox != mainLeg
                && mainLeg->rect().intersects(avoidBox->rect())) {
                hits = 1;
            }
        }

        if (tempHideBox) {
            tempHideBox->setVisible(wasBoxVis);
            g->replot();
        }
        const QwtScaleDiv *yAfter = pw->axisScaleDiv(QwtPlot::yLeft);
        return yBefore && yAfter
                && (std::abs(yAfter->lowerBound() - yLoBefore) > 1e-12
                    || std::abs(yAfter->upperBound() - yHiBefore) > 1e-12);
    };

    auto clampBoxInCanvas = [&](Legend *box) {
        if (!box || !pw->canvas())
            return;
        const QRect cRectNow = pw->canvas()->rect();
        const QRect finalRect = box->rect();
        if (!cRectNow.contains(finalRect)) {
            const int clampedL = qBound(
                    cRectNow.left() + 2, finalRect.left(),
                    std::max(cRectNow.left() + 2, cRectNow.right() - finalRect.width() - 2));
            const int clampedT = qBound(
                    cRectNow.top() + 2, finalRect.top(),
                    std::max(cRectNow.top() + 2, cRectNow.bottom() - finalRect.height() - 2));
            box->setOrigin(QPoint(clampedL, clampedT));
        }
    };

    auto placeAutoSummaryBox = [&](Legend *box, bool allowInitialExpand) {
        if (!box || !pw->canvas())
            return;
        auto needsFrameOrLegendFix = [&]() -> bool {
            const QRect cRect = pw->canvas()->rect();
            const QRect safeCanvas = (cRect.width() >= 20 && cRect.height() >= 20)
                    ? cRect.adjusted(1, 1, -1, -1)
                    : cRect;
            const QRect bRect = box->rect();
            if (!safeCanvas.contains(bRect))
                return true;
            Legend *legNow = (g->isLegendVisible() && g->legend() && g->legend() != box)
                    ? g->legend()
                    : nullptr;
            if (legNow && legNow->isVisible() && bRect.intersects(legNow->rect()))
                return true;
            return false;
        };
        auto hasCurveOverlap = [&]() -> bool {
            return g->countRectCurveOverlapSamples(box->rect(), 2) > 0;
        };

        const QwtScaleDiv *yPre = pw->axisScaleDiv(QwtPlot::yLeft);
        const double yLoPre = yPre ? yPre->lowerBound() : 0.0;
        const double yHiPre = yPre ? yPre->upperBound() : 0.0;
        const double ySpanPre = yHiPre - yLoPre;
        const double maxAllowedYHi = (ySpanPre > 0.0 && std::isfinite(ySpanPre))
                ? (yLoPre + 2.6 * ySpanPre)
                : std::numeric_limits<double>::infinity();

        CurveMathTools::placeCalloutAutoAvoid(g, box, 14, allowInitialExpand, true,
                                              maxAllowedYHi);
        g->replot();

        const QRect cRect0 = pw->canvas()->rect();
        if (cRect0.width() >= 40 && cRect0.height() >= 40
            && (needsFrameOrLegendFix() || hasCurveOverlap())) {
            const QFont savedFont = box->font();
            const double savedX = box->xValue();
            const double savedY = box->yValue();

            CurveMathTools::placeCalloutAutoAvoid(g, box, 6, allowInitialExpand, true,
                                                  maxAllowedYHi);
            g->replot();
            QFont fnt = box->font();
            double curPt = (fnt.pointSizeF() > 0.0) ? fnt.pointSizeF() : double(fnt.pointSize());
            const double minPt = needsFrameOrLegendFix() ? 5.5 : 6.0;
            while ((needsFrameOrLegendFix() || hasCurveOverlap()) && curPt > minPt + 0.05) {
                curPt = std::max(minPt, curPt - 0.5);
                fnt.setPointSizeF(curPt);
                fnt.setHintingPreference(QFont::PreferNoHinting);
                box->setFont(fnt);
                CurveMathTools::placeCalloutAutoAvoid(g, box, 6, allowInitialExpand, true,
                                                      maxAllowedYHi);
                g->replot();
            }
            if (allowInitialExpand && hasCurveOverlap()) {
                CurveMathTools::placeCalloutAutoAvoid(g, box, 6, true, true,
                                                      yLoPre + 3.25 * ySpanPre);
                g->replot();
            }
            if (!needsFrameOrLegendFix() && hasCurveOverlap()) {
                const int shrunkHits = g->countRectCurveOverlapSamples(box->rect(), 2);
                box->setFont(savedFont);
                box->setOriginCoord(savedX, savedY);
                g->replot();
                if (needsFrameOrLegendFix()
                    || g->countRectCurveOverlapSamples(box->rect(), 2) > shrunkHits) {
                    box->setFont(fnt);
                    CurveMathTools::placeCalloutAutoAvoid(g, box, 6, false, true);
                    g->replot();
                }
            }
            clampBoxInCanvas(box);
        }
    };

    auto clampUserSummaryOrigin = [&](Legend *box) {
        if (!box || !pw->canvas())
            return;
        const QRect cRect = pw->canvas()->rect();
        const QRect bRect = box->rect();
        if (hasUserSummaryOrigin || !cRect.contains(bRect)) {
            const QPoint target = hasUserSummaryOrigin ? userSummaryOrigin : bRect.topLeft();
            const int cx = qBound(cRect.left() + 2, target.x(),
                                  std::max(cRect.left() + 2, cRect.right() - bRect.width() - 2));
            const int cy = qBound(cRect.top() + 2, target.y(),
                                  std::max(cRect.top() + 2, cRect.bottom() - bRect.height() - 2));
            box->setOrigin(QPoint(cx, cy));
        }
    };

    if (sumMrk) {
        g->replot();
        if (sumMrk->autoCalloutMark() != Legend::AutoCalloutMark::User) {
            placeAutoSummaryBox(sumMrk, true);
            if (legendNeedsHeal(sumMrk)) {
                if (healAutoLegend(nullptr, sumMrk))
                    placeAutoSummaryBox(sumMrk, false);
            }
        } else if (pw->canvas()) {
            clampUserSummaryOrigin(sumMrk);
            if (legendNeedsHeal(sumMrk)) {
                if (healAutoLegend(nullptr, sumMrk))
                    clampUserSummaryOrigin(sumMrk);
            }
        }
    } else {
        g->replot();
        if (legendNeedsHeal(nullptr))
            healAutoLegend(nullptr, nullptr);
    }
}

} // namespace

// ============================================================================
// RecalcManager Implementation
// ============================================================================

RecalcManager::RecalcManager(ApplicationWindow *app) : QObject(nullptr), d_app(app) {}

RecalcManager *RecalcManager::existing(ApplicationWindow *app)
{
    RecalcManagerRegistry &reg = recalcRegistry();
    if (!app)
        return reg.defaultMgr;
    return reg.perWindow.value(app, nullptr);
}

namespace {
//! The text a fit writes on the graph itself (not the result box of the fit dialog) keeps its
//! place: it was not put clear of the data, and looking for such a place takes very long for the
//! large text of several peaks. The box of a single peak widened the axis for its place, which
//! changes with the data: it is placed anew.
bool summaryStaysInPlace(const QVariantMap &params)
{
    const QString text = params.value(QStringLiteral("legendText")).toString();
    if (text == QLatin1String("peaks") && params.value(QStringLiteral("peaks")).toInt() == 1)
        return false;
    return params.contains(QStringLiteral("legendText"));
}
} // namespace

RecalcManager *RecalcManager::instance(ApplicationWindow *app)
{
    RecalcManagerRegistry &reg = recalcRegistry();
    if (!app) {
        if (!reg.defaultMgr)
            reg.defaultMgr = new RecalcManager(nullptr);
        return reg.defaultMgr;
    }

    auto it = reg.perWindow.constFind(app);
    if (it != reg.perWindow.constEnd())
        return it.value();

    RecalcManager *mgr = new RecalcManager(app);
    reg.perWindow.insert(app, mgr);
    if (!app || app->persistsUserSettings())
        future::Table::migrateLegacyUserFunctionsInSettings(ApplicationWindow::getSettings());
    QObject::connect(app, &ApplicationWindow::graphSourceTableChanged, mgr, [mgr](Table *t) {
        if (!t || mgr->d_recalculating || mgr->d_draining_pending_mods || mgr->d_in_mod_dispatch
            || Table::isUndoRedoReplaying()) {
            return;
        }
        QScopedValueRollback<bool> guard(mgr->d_recalculating, true);
        QVector<QPointer<Graph>> touched;
        for (const RecalcLink &lnk : mgr->d_links) {
            if (!mgr->isLinkAlive(lnk) || lnk.srcTable != t || !lnk.graph
                || mgr->effectiveMode(lnk) == Disabled) {
                continue;
            }
            // Many cells are being written: the recalculation at the end places everything.
            if (mgr->d_defer_auto_depth > 0 && lnk.dirty && mgr->effectiveMode(lnk) == Auto)
                continue;
            Graph *g = lnk.graph.data();
            Plot *pw = g->plotWidget();
            if (!pw)
                continue;
            Legend *sumMrk = (lnk.summaryMarkerId >= 0 && !summaryStaysInPlace(lnk.params)
                              && g->textMarkerKeys().contains(lnk.summaryMarkerId))
                    ? dynamic_cast<Legend *>(pw->marker(lnk.summaryMarkerId))
                    : nullptr;
            finalizeRecalcGraphLayout(g, sumMrk, false, QPoint());
            if (!touched.contains(lnk.graph))
                touched.append(lnk.graph);
        }
        for (const QPointer<Graph> &g : touched) {
            if (g)
                g->replot();
        }
    });
    // Release the manager together with its window. The links only hold QPointers, so nothing
    // dangles while the window is being torn down.
    QObject::connect(static_cast<QObject *>(app), &QObject::destroyed, mgr, [app, mgr]() {
        recalcRegistry().perWindow.remove(app);
        mgr->deleteLater();
    });
    return mgr;
}

void RecalcManager::beginDeferAutoRecalc()
{
    ++d_defer_auto_depth;
}

void RecalcManager::endDeferAutoRecalc()
{
    if (d_defer_auto_depth <= 0)
        return;
    --d_defer_auto_depth;
    if (d_defer_auto_depth == 0 && d_has_deferred_dirty) {
        d_has_deferred_dirty = false;
        recalculatePending();
    }
}

void RecalcManager::recalculatePending()
{
    if (d_recalculating || Table::isUndoRedoReplaying())
        return;
    if (d_defer_auto_depth > 0) {
        d_has_deferred_dirty = true;
        return;
    }
    ScopedPendingModDrain drainGuard(this);
    QVector<int> autoDirtyIds;
    for (const RecalcLink &lnk : d_links) {
        if (isLinkAlive(lnk) && lnk.dirty && effectiveMode(lnk) == Auto)
            autoDirtyIds.append(lnk.id);
    }
    for (int id : autoDirtyIds)
        executeLinkById(id);

    QList<Graph *> graphs;
    for (const RecalcLink &lnk : d_links) {
        if (lnk.graph && !graphs.contains(lnk.graph.data()))
            graphs.append(lnk.graph.data());
    }
    for (Graph *g : graphs)
        updateLockBadge(g);
}

bool RecalcManager::markLinksOlderThanData(Graph *g, quint64 since)
{
    bool marked = false;
    for (RecalcLink &lnk : d_links) {
        if (lnk.graph != g || !isLinkAlive(lnk) || effectiveMode(lnk) == Disabled)
            continue;
        for (const Table *t : { lnk.srcTable.data(), lnk.weightTable.data() }) {
            if (t && t->property(kDataSeqProperty).toULongLong() > since)
                lnk.dirty = marked = true;
        }
    }
    if (marked)
        updateLockBadge(g);
    return marked;
}

bool RecalcManager::isLinkAlive(const RecalcLink &lnk) const
{
    return !lnk.srcTable.isNull() && (!lnk.app.isNull() || !d_app.isNull())
            && (!lnk.graph.isNull() || !lnk.resultTable.isNull());
}

void RecalcManager::pruneDeadLinks()
{
    for (int i = d_links.size() - 1; i >= 0; --i) {
        if (!isLinkAlive(d_links[i]))
            d_links.removeAt(i);
    }
}

RecalcManager::RecalcMode RecalcManager::effectiveMode(const RecalcLink &lnk) const
{
    return static_cast<RecalcMode>(std::max(int(lnk.mode), int(d_mode)));
}

void RecalcManager::setRecalcMode(RecalcMode mode)
{
    // The global switch is layered over the links' own modes instead of overwriting them, so
    // switching it back restores every link to the mode chosen for it (N1-01).
    d_mode = mode;
    pruneDeadLinks();
    recalculatePending();
}

RecalcManager::RecalcMode RecalcManager::linkRecalcMode(int linkId) const
{
    const int idx = findLinkIndexById(linkId);
    return idx >= 0 ? d_links[idx].mode : d_mode;
}

RecalcManager::RecalcMode RecalcManager::effectiveLinkRecalcMode(int linkId) const
{
    const int idx = findLinkIndexById(linkId);
    return idx >= 0 ? effectiveMode(d_links[idx]) : d_mode;
}

void RecalcManager::setLinkRecalcMode(int linkId, RecalcMode mode)
{
    const int idx = findLinkIndexById(linkId);
    if (idx < 0)
        return;
    d_links[idx].mode = mode;
    QPointer<Graph> g = d_links[idx].graph;
    if (effectiveMode(d_links[idx]) == Auto && d_links[idx].dirty) {
        ScopedPendingModDrain drainGuard(this);
        executeLinkById(linkId);
    }
    if (g)
        updateLockBadge(g.data());
}

void RecalcManager::setGraphRecalcMode(Graph *g, RecalcMode mode)
{
    if (!g)
        return;
    QPointer<Graph> guard(g);
    ScopedPendingModDrain drainGuard(this);
    QVector<int> ids;
    for (RecalcLink &lnk : d_links) {
        if (lnk.graph.data() == g) {
            lnk.mode = mode;
            ids.append(lnk.id);
        }
    }
    for (int id : ids) {
        const int idx = findLinkIndexById(id);
        if (idx >= 0 && isLinkAlive(d_links[idx]) && d_links[idx].dirty
            && effectiveMode(d_links[idx]) == Auto)
            executeLinkById(id);
    }
    if (guard)
        updateLockBadge(guard.data());
}

QVector<int> RecalcManager::linkIds(Graph *g) const
{
    QVector<int> ids;
    for (const RecalcLink &lnk : d_links) {
        if (!isLinkAlive(lnk))
            continue;
        if (g ? lnk.graph.data() == g : lnk.graph.isNull())
            ids.append(lnk.id);
    }
    return ids;
}

QVariantMap RecalcManager::linkParams(int linkId) const
{
    const int idx = findLinkIndexById(linkId);
    return idx >= 0 ? paramsNow(d_links[idx]) : QVariantMap();
}

Table *RecalcManager::linkResultTable(int linkId) const
{
    const int idx = findLinkIndexById(linkId);
    return idx >= 0 ? d_links[idx].resultTable.data() : nullptr;
}

int RecalcManager::findLinkIndexById(int id) const
{
    for (int i = 0; i < d_links.size(); ++i) {
        if (d_links[i].id == id)
            return i;
    }
    return -1;
}

bool RecalcManager::executeLinkById(int id)
{
    if (d_recalculating)
        return false;
    const int idx = findLinkIndexById(id);
    if (idx < 0)
        return false;
    ScopedPendingModDrain drainGuard(this);
    const quint64 execStartSeq = ++d_event_seq;
    RecalcLink copy = d_links[idx];
    copy.lastError.clear();
    const bool ok = executeLink(copy);
    const int postIdx = findLinkIndexById(id);
    if (postIdx >= 0) {
        RecalcLink &dst = d_links[postIdx];
        dst.lastError = ok ? QString() : copy.lastError;
        dst.resultTable = copy.resultTable;
        if (ok) {
            dst.dirty = false;
            dst.lastExecSeq = execStartSeq;
            dst.srcCurveTitle = copy.srcCurveTitle;
            dst.outCurveTitle = copy.outCurveTitle;
            dst.extraCurveTitles = copy.extraCurveTitles;
            dst.drawn = copy.drawn;
        } else {
            // Keep the previous output and the old link state; the link stays pending so that
            // the next recalculation (or the lock badge) retries it.
            dst.dirty = true;
        }
    }
    if (!ok) {
        if (copy.lastError.isEmpty())
            copy.lastError = tr("The recalculation could not be completed.");
        if (postIdx >= 0)
            d_links[postIdx].lastError = copy.lastError;
        reportLinkFailure(copy, copy.lastError);
        // reportLinkFailure() may run event handlers; refresh the badge of the affected graph.
        if (Graph *g = copy.graph.data())
            updateLockBadge(g);
    }
    return ok;
}

void RecalcManager::reportLinkFailure(const RecalcLink &link, const QString &message)
{
    const QString text = tr("Recalc failed: %1").arg(message);
    ApplicationWindow *app = link.app ? link.app.data() : d_app.data();
    if (app) {
        if (QStatusBar *sb = app->statusBar())
            sb->showMessage(text, 10000);
    }
    emit linkFailed(link.graph.data(), message);
}

QString RecalcManager::lastError(Graph *g) const
{
    for (const RecalcLink &lnk : d_links) {
        if (!isLinkAlive(lnk))
            continue;
        if (g && lnk.graph.data() != g)
            continue;
        if (!lnk.lastError.isEmpty())
            return lnk.lastError;
    }
    return QString();
}

QString RecalcManager::lastErrorForLink(int linkId) const
{
    const int idx = findLinkIndexById(linkId);
    return idx >= 0 ? d_links[idx].lastError : QString();
}

void RecalcManager::connectLinkSources(Graph *g, Table *srcTable, Table *resultTable)
{
    if (srcTable)
        connect(srcTable, &Table::modifiedData, this, &RecalcManager::onTableDataModified,
                Qt::UniqueConnection);
    if (g)
        connect(g, &QObject::destroyed, this, &RecalcManager::onGraphDestroyed,
                Qt::UniqueConnection);
    if (resultTable)
        connect(resultTable, &QObject::destroyed, this, &RecalcManager::onGraphDestroyed,
                Qt::UniqueConnection);
}

namespace {
//! Full name of the column with the weights of a fit link (empty without weights).
QString weightColumn(const QVariantMap &params)
{
    return params.value(QStringLiteral("fit")).toMap().value(QStringLiteral("weightColumn")).toString();
}

void setWeightColumn(QVariantMap &params, const QString &column)
{
    QVariantMap fit = params.value(QStringLiteral("fit")).toMap();
    fit.insert(QStringLiteral("weightColumn"), column);
    params.insert(QStringLiteral("fit"), fit);
}
} // namespace

void RecalcManager::bindWeightTable(RecalcLink &link)
{
    const QString column = weightColumn(link.params);
    link.weightTable = (column.isEmpty() || !link.app) ? nullptr : link.app->table(column);
    connectLinkSources(nullptr, link.weightTable);
}

future::RowRange RecalcManager::inputRows(const RecalcLink &link)
{
    if (link.graph || !link.srcTable || !link.params.contains(QStringLiteral("startRow")))
        return future::RowRange();
    return future::RowRange(link.srcTable->d_future_table,
                            qMax(0, link.params.value(QStringLiteral("startRow")).toInt()),
                            link.params.value(QStringLiteral("endRow"), -1).toInt());
}

QVariantMap RecalcManager::paramsNow(const RecalcLink &link)
{
    QVariantMap params = link.params;
    if (!link.rows.isWhole()) {
        link.rows.follow();
        params.insert(QStringLiteral("startRow"), link.rows.first());
        params.insert(QStringLiteral("endRow"), link.rows.last());
    }
    return params;
}

void RecalcManager::storeSelectedRange(Graph *g, const QString &curveTitle, QVariantMap &params)
{
    if (!g || !g->rangeSelectorsEnabled())
        return;
    double from = 0.0, to = 0.0;
    g->range(g->curveIndex(g->curve(curveTitle)), from, to);
    const PlotCurve::DataBounds all = PlotCurve::dataBounds(g->curve(curveTitle));
    if (from < to && (from > all.minX || to < all.maxX)) {
        params.insert(QStringLiteral("xFrom"), from);
        params.insert(QStringLiteral("xTo"), to);
    }
}

int RecalcManager::registerLink(ApplicationWindow *app, Graph *g, Table *srcTable,
                                const QString &srcCurveTitle, const QString &outCurveTitle,
                                OpType op, const QVariantMap &params, Table *resultTable,
                                RecalcMode mode, Table *plotTable)
{
    ApplicationWindow *effApp = app ? app : d_app.data();
    if (effApp)
        d_app = effApp;
    if (!effApp || (!g && (!srcTable || !resultTable)))
        return -1;

    // Never reallocate or prune d_links re-entrantly while executeLink is running
    if (d_recalculating) {
        const QString resolvedSrc = g ? resolveCurveForRegistration(g, srcCurveTitle) : srcCurveTitle;
        for (RecalcLink &existing : d_links) {
            if (existing.graph == g && existing.op == op
                && (existing.srcCurveTitle == resolvedSrc || existing.srcTable == srcTable)) {
                if (!outCurveTitle.isEmpty())
                    existing.outCurveTitle = outCurveTitle;
                if (resultTable && resultTable != existing.srcTable)
                    existing.resultTable = resultTable;
                existing.mode = mode;
                return existing.id;
            }
        }
        return 0;
    }

    pruneDeadLinks();

    QString resolvedSrc = srcCurveTitle;
    resolvedSrc.remove(rowIndexColumn()); // "X:Y" of worksheet input: an empty X
    Table *effSrcTable = srcTable;
    if (g) {
        // A source curve that cannot be found is an error; never fall back to another curve.
        resolvedSrc = resolveCurveForRegistration(g, srcCurveTitle);
        if (resolvedSrc.isEmpty())
            return -1;
        if (!effSrcTable) {
            if (auto *dc = dynamic_cast<DataCurve *>(g->curve(resolvedSrc)))
                effSrcTable = dc->table();
        }
    }
    if (!effSrcTable)
        return -1;
    if (resultTable == effSrcTable)
        resultTable = nullptr;
    if (plotTable == effSrcTable)
        plotTable = nullptr;
    if (!g && !resultTable)
        return -1;

    const QString effOut = outCurveTitle;

    connectLinkSources(g, effSrcTable, resultTable);

    QPointer<Graph> gGuard(g);

    // Update in place if an identical link already exists. A link without an output curve on
    // the graph (integration not plotted, derivative drawn on a graph of its own) is only the
    // same link if it writes to the same result sheet / plot table: running the operation again
    // with another range makes a second result, which must keep its own link (N1-02).
    for (int i = 0; i < d_links.size(); ++i) {
        RecalcLink &existing = d_links[i];
        const bool sameOutput = !effOut.isEmpty()
                ? (existing.outCurveTitle == effOut || existing.desiredOutTitle == outCurveTitle)
                : (existing.resultTable == resultTable && existing.plotTable == plotTable
                   && (existing.outCurveTitle.isEmpty() || paramsNow(existing) == params));
        const bool sameTarget = g
                ? (existing.graph == g && existing.srcTable == effSrcTable
                   && existing.srcCurveTitle == resolvedSrc && existing.op == op && sameOutput)
                : (existing.graph.isNull() && existing.srcTable == effSrcTable
                   && existing.resultTable == resultTable && existing.op == op);
        if (sameTarget) {
            const int existingId = existing.id;
            existing.app = effApp;
            existing.params = params;
            existing.rows = inputRows(existing);
            bindWeightTable(existing);
            existing.resultTable = resultTable;
            existing.plotTable = plotTable;
            existing.mode = mode;
            if (!outCurveTitle.isEmpty())
                existing.desiredOutTitle = outCurveTitle;
            if (!effOut.isEmpty())
                existing.outCurveTitle = effOut;
            existing.drawn = g && g->curve(existing.outCurveTitle) != nullptr;
            const bool needExec = (g && mode == Auto
                                   && (existing.outCurveTitle.isEmpty()
                                       || g->curve(existing.outCurveTitle) == nullptr));
            if (needExec)
                executeLinkById(existingId);
            if (gGuard)
                updateLockBadge(gGuard.data());
            return existingId;
        }
    }

    RecalcLink link;
    link.id = d_next_id++;
    link.app = effApp;
    link.graph = g;
    link.srcTable = effSrcTable;
    link.srcCurveTitle = resolvedSrc;
    link.outCurveTitle = effOut;
    link.desiredOutTitle = outCurveTitle;
    link.op = op;
    link.params = params;
    link.rows = inputRows(link);
    bindWeightTable(link);
    link.resultTable = resultTable;
    link.plotTable = plotTable;
    link.mode = mode;
    link.dirty = false;
    link.drawn = g && !effOut.isEmpty() && g->curve(effOut) != nullptr;

    const int newId = link.id;
    const bool isSheetOnlyOp = !g
            || (op == OpIntegrate
                && !params.value(QStringLiteral("plotResult"), false).toBool())
            || op == OpDifferentiate;
    const bool needExec = (g && mode == Auto
                           && !(isSheetOnlyOp && resultTable != nullptr)
                           && (link.outCurveTitle.isEmpty() || g->curve(link.outCurveTitle) == nullptr));
    d_links.append(link);
    if (g) {
        connect(g, &QObject::destroyed, this, [this, newId]() {
            const int idx = findLinkIndexById(newId);
            if (idx >= 0)
                d_links.removeAt(idx);
        });
    } else if (resultTable) {
        connect(resultTable, &QObject::destroyed, this, [this, newId]() {
            const int idx = findLinkIndexById(newId);
            if (idx >= 0)
                d_links.removeAt(idx);
        });
    }

    // If caller registered a live link before running the operation, materialize the output curve immediately in Auto mode
    if (needExec)
        executeLinkById(newId);

    if (gGuard)
        updateLockBadge(gGuard.data());
    return newId;
}

void RecalcManager::setLinkSummaryMarker(int linkId, const Legend *marker)
{
    const int idx = findLinkIndexById(linkId);
    Graph *g = idx >= 0 ? d_links[idx].graph.data() : nullptr;
    if (!g || !marker)
        return;
    for (int key : g->textMarkerKeys()) {
        if (g->textMarker(key) == marker)
            d_links[idx].summaryMarkerId = key;
    }
}

void RecalcManager::setLinkSummaryMarkerId(int linkId, long markerId)
{
    const int idx = findLinkIndexById(linkId);
    if (idx >= 0)
        d_links[idx].summaryMarkerId = markerId;
}

void RecalcManager::setLinkExtraCurveTitles(int linkId, const QStringList &titles)
{
    const int idx = findLinkIndexById(linkId);
    if (idx >= 0)
        d_links[idx].extraCurveTitles = titles;
}

void RecalcManager::removeLinksForGraph(Graph *g)
{
    if (!g)
        return;
    for (int i = d_links.size() - 1; i >= 0; --i) {
        if (d_links[i].graph == g || !isLinkAlive(d_links[i]))
            d_links.removeAt(i);
    }
    updateLockBadge(g);
}

int RecalcManager::activeLinkCount(Graph *g) const
{
    int count = 0;
    for (const RecalcLink &lnk : d_links) {
        if (!isLinkAlive(lnk))
            continue;
        if (!g || lnk.graph == g)
            ++count;
    }
    return count;
}

bool RecalcManager::hasDirtyLinks(Graph *g) const
{
    for (const RecalcLink &lnk : d_links) {
        if (!isLinkAlive(lnk))
            continue;
        if ((!g || lnk.graph == g) && lnk.dirty)
            return true;
    }
    return false;
}

int RecalcManager::recalculateAll(Graph *filterGraph)
{
    if (d_recalculating || Table::isUndoRedoReplaying())
        return 0;

    pruneDeadLinks();
    ScopedPendingModDrain drainGuard(this);
    int updated = 0;
    QVector<QPointer<Graph>> touchedGraphs;
    QPointer<Graph> filterGuard(filterGraph);

    QVector<int> linkIds;
    linkIds.reserve(d_links.size());
    for (const RecalcLink &lnk : d_links) {
        if (!isLinkAlive(lnk) || effectiveMode(lnk) == Disabled)
            continue;
        if (filterGraph && lnk.graph != filterGraph)
            continue;
        linkIds.append(lnk.id);
    }

    for (int id : linkIds) {
        const int idx = findLinkIndexById(id);
        if (idx < 0 || !isLinkAlive(d_links[idx]) || effectiveMode(d_links[idx]) == Disabled)
            continue;
        QPointer<Graph> gPtr = d_links[idx].graph;
        if (executeLinkById(id)) {
            const int postIdx = findLinkIndexById(id);
            if (postIdx >= 0)
                d_links[postIdx].dirty = false;
            ++updated;
            if (gPtr && !touchedGraphs.contains(gPtr))
                touchedGraphs.append(gPtr);
        }
    }

    for (const QPointer<Graph> &g : touchedGraphs) {
        if (g)
            updateLockBadge(g.data());
    }
    if (filterGuard && !touchedGraphs.contains(filterGuard))
        updateLockBadge(filterGuard.data());

    return updated;
}

void RecalcManager::enqueuePendingTableMod(Table *t, const QString &colName)
{
    if (!t)
        return;
    const quint64 seq = ++d_event_seq;
    for (PendingTableMod &pm : d_pending_table_mods) {
        if (pm.table.data() == t && pm.colName == colName) {
            pm.seq = seq;
            return;
        }
    }
    constexpr int kMaxPendingTableMods = 4096;
    if (d_pending_table_mods.size() >= kMaxPendingTableMods)
        return;
    d_pending_table_mods.append(PendingTableMod{ QPointer<Table>(t), colName, seq });
}

void RecalcManager::drainPendingTableMods()
{
    if (d_recalculating || d_draining_pending_mods)
        return;

    QScopedValueRollback<bool> drainRunning(d_draining_pending_mods, true);
    QVector<QPointer<Graph>> touchedGraphs;
    const int maxWaves = qBound(8, d_links.size() * 3 + 4, 64);
    for (int wave = 0; wave < maxWaves && !d_pending_table_mods.isEmpty(); ++wave) {
        const QVector<PendingTableMod> batch = d_pending_table_mods;
        d_pending_table_mods.clear();
        for (const PendingTableMod &pm : batch) {
            if (!pm.table)
                continue;
            processTableDataModified(pm.table.data(), pm.colName, pm.seq, d_pass_exec_counts,
                                     touchedGraphs);
        }
    }
    d_pending_table_mods.clear();
    d_pass_exec_counts.clear();

    for (const QPointer<Graph> &g : touchedGraphs) {
        if (g)
            updateLockBadge(g.data());
    }
}

void RecalcManager::processTableDataModified(Table *t, const QString &colName, quint64 minModSeq,
                                             QHash<int, int> &execCountsInPass,
                                             QVector<QPointer<Graph>> &touchedGraphs)
{
    if (!t)
        return;

    pruneDeadLinks();

    QVector<int> queue;
    QSet<int> queuedIds;
    auto enqueueForTable = [&](Table *srcTbl) {
        if (!srcTbl)
            return;
        for (const RecalcLink &lnk : d_links) {
            if (!isLinkAlive(lnk) || (lnk.srcTable != srcTbl && lnk.weightTable != srcTbl)
                || lnk.resultTable == srcTbl)
                continue;
            if (!queuedIds.contains(lnk.id)) {
                queuedIds.insert(lnk.id);
                queue.append(lnk.id);
            }
        }
    };
    enqueueForTable(t);

    const bool undoReplay = Table::isUndoRedoReplaying();
    constexpr int kMaxLinkExecsPerPass = 3;
    for (int qi = 0; qi < queue.size(); ++qi) {
        const int id = queue[qi];
        const int idx = findLinkIndexById(id);
        if (idx < 0 || !isLinkAlive(d_links[idx])
            || d_links[idx].resultTable == d_links[idx].srcTable)
            continue;

        QPointer<Graph> g = d_links[idx].graph;
        if (d_links[idx].srcTable == t && !colName.isEmpty() && g)
            g->updateCurvesData(t, colName);

        const int curIdx = findLinkIndexById(id);
        if (curIdx < 0 || !isLinkAlive(d_links[curIdx]))
            continue;

        if (minModSeq > 0 && (d_links[curIdx].srcTable == t || d_links[curIdx].weightTable == t)
            && d_links[curIdx].lastExecSeq >= minModSeq) {
            continue;
        }

        const RecalcMode effMode = effectiveMode(d_links[curIdx]);
        if (effMode == Disabled)
            continue;

        if (undoReplay || effMode == Manual || d_defer_auto_depth > 0) {
            // Never push commands onto d_project->undoStack() while an Undo/Redo replay runs,
            // and coalesce Auto recalculations while deferred.
            d_links[curIdx].dirty = true;
            if (d_defer_auto_depth > 0 && effMode == Auto)
                d_has_deferred_dirty = true;
            if (g && !touchedGraphs.contains(g))
                touchedGraphs.append(g);
            // Also mark downstream chained links dirty (cycle-guarded by queuedIds).
            if (Table *resTbl = d_links[curIdx].resultTable.data())
                enqueueForTable(resTbl);
            if (g) {
                if (QwtPlotCurve *oc = g->curve(d_links[curIdx].outCurveTitle)) {
                    if (auto *dc = dynamic_cast<DataCurve *>(oc))
                        enqueueForTable(dc->table());
                }
            }
        } else if (effMode == Auto) {
            if (execCountsInPass.value(id, 0) >= kMaxLinkExecsPerPass)
                continue;
            execCountsInPass[id] = execCountsInPass.value(id, 0) + 1;
            if (executeLinkById(id)) {
                const int postIdx = findLinkIndexById(id);
                if (postIdx >= 0) {
                    d_links[postIdx].dirty = false;
                    // Propagate topological downstream recalculation (cycle-guarded by queuedIds).
                    if (Table *resTbl = d_links[postIdx].resultTable.data())
                        enqueueForTable(resTbl);
                    if (g) {
                        if (QwtPlotCurve *oc = g->curve(d_links[postIdx].outCurveTitle)) {
                            if (auto *dc = dynamic_cast<DataCurve *>(oc))
                                enqueueForTable(dc->table());
                        }
                    }
                }
            }
            if (g && !touchedGraphs.contains(g))
                touchedGraphs.append(g);
        }
    }
}

void RecalcManager::onTableDataModified(Table *t, const QString &colName)
{
    if (!t)
        return;
    t->setProperty(kDataSeqProperty, ++d_event_seq);

    // Cross-table formulas (e.g. evaluateCrossTableDag triggered when executeLink writes a
    // result sheet) mutate downstream tables while d_recalculating == true. Queue those
    // triggers so downstream <ToriRecalcLinks> / <ToriWorksheetRecalcLinks> run after the
    // outer link pass instead of being dropped.
    if (d_recalculating || d_draining_pending_mods || d_in_mod_dispatch) {
        enqueuePendingTableMod(t, colName);
        return;
    }

    ScopedPendingModDrain drainGuard(this);
    QScopedValueRollback<bool> dispatchGuard(d_in_mod_dispatch, true);
    QVector<QPointer<Graph>> touchedGraphs;
    processTableDataModified(t, colName, 0, d_pass_exec_counts, touchedGraphs);

    for (const QPointer<Graph> &g : touchedGraphs) {
        if (g)
            updateLockBadge(g.data());
    }
}

void RecalcManager::onGraphDestroyed(QObject *obj)
{
    Q_UNUSED(obj);
    // Per-link destroyed lambdas remove links by ID without invoking QPointer<Graph>::data()
    // during QWidget::~QWidget() after ~Graph() has already run.
    pruneDeadLinks();
}

namespace {
//! The models the Nonlinear Curve Fit dialog fits with a class of its own (see
//! FitDialog::fitBuiltInFunction()); nullptr for the models of NonLinearFit.
std::unique_ptr<Fit> createDialogFitter(ApplicationWindow *app, Graph *g, const QString &model)
{
    Fit *fitter = nullptr;
    if (model == QLatin1String("ExpDecay1") || model == QLatin1String("ExpGrowth"))
        fitter = new ExponentialFit(app, g, model == QLatin1String("ExpGrowth"));
    else if (model == QLatin1String("ExpDecay2"))
        fitter = new TwoExpFit(app, g);
    else if (model == QLatin1String("ExpDecay3"))
        fitter = new ThreeExpFit(app, g);
    else if (model == QLatin1String("Boltzmann"))
        fitter = new SigmoidalFit(app, g);
    else if (model == QLatin1String("GaussAmp"))
        fitter = new GaussAmpFit(app, g);
    return std::unique_ptr<Fit>(fitter);
}
} // namespace

bool RecalcManager::executeLink(RecalcLink &link)
{
    if (d_recalculating || Table::isUndoRedoReplaying())
        return false;

    ApplicationWindow *app = link.app ? link.app.data() : d_app.data();
    Graph *g = link.graph.data();
    Table *srcTbl = link.srcTable.data();
    const bool worksheetOnly = (!g && !link.resultTable.isNull());
    if (!app || !srcTbl || (!g && !worksheetOnly)) {
        link.lastError = tr("The graph or the source table of the link no longer exists.");
        return false;
    }
    link.params = paramsNow(link);

    QScopedValueRollback<bool> recalcGuard(d_recalculating, true);
    ScopedProjectUndoSuppressor undoSuppress(app->project());
    ScopedMultiLayerUndoSuppressor mlUndoSuppress(g ? g->multiLayerParent() : nullptr);
    QScopedValueRollback<bool> logGuard(app->writeFitResultsToLog, false);
    QScopedValueRollback<bool> pasteGuard(app->pasteFitResultsToPlot, false);

    QString srcCurve;
    QVector<long> beforeKeys;
    QwtPlotCurve *srcCurvePtr = nullptr;
    QString oldOutTitle;
    long oldOutKey = -1;
    Table *oldOutTable = nullptr;
    bool hasSavedPen = false;
    QPen savedPen;
    QString oldLegendLabel;
    //! Peak and band curves of the previous result: their names and looks are kept.
    struct OldExtra
    {
        QString title;
        QPen pen;
        QString legendLabel;
        bool deleted = false; //!< the user removed this curve from the graph
    };
    QVector<OldExtra> oldExtras;
    QVector<long> oldExtraKeys;
    QStringList oldExtraBandBases;
    bool outDeleted = false; // the user removed the curve of the previous result from the graph
    QString oldDataTable; // the worksheet the previous curves are drawn from
    bool hasUserSummaryOrigin = false;
    QPoint userSummaryOrigin;

    if (g) {
        if (link.summaryMarkerId >= 0 && g->textMarkerKeys().contains(link.summaryMarkerId)
            && g->plotWidget() && g->plotWidget()->canvas()) {
            if (Legend *sumMrk = dynamic_cast<Legend *>(
                        g->plotWidget()->marker(link.summaryMarkerId))) {
                if (sumMrk->autoCalloutMark() == Legend::AutoCalloutMark::User) {
                    const QRect bRect = sumMrk->rect();
                    if (g->plotWidget()->canvas()->rect().intersects(bRect)) {
                        userSummaryOrigin = bRect.topLeft();
                        hasUserSummaryOrigin = true;
                    }
                }
            }
        }
        // Refresh all DataCurves on g backed by srcTbl so Fit/Filter sees up-to-date X/Y values
        for (int c = 0; c < srcTbl->numCols(); ++c)
            g->updateCurvesData(srcTbl, srcTbl->colName(c));

        // Strict lookup: if the source curve is gone (removed or renamed) the link must not be
        // re-bound to some other curve. Leave the old output alone and report the problem.
        srcCurve = resolveGraphCurveTitle(g, link.srcCurveTitle);
        if (srcCurve.isEmpty() || !g->curve(srcCurve)) {
            link.lastError =
                    tr("Source curve \"%1\" was not found on the graph.").arg(link.srcCurveTitle);
            return false;
        }
        link.srcCurveTitle = srcCurve;

        // The previous output (curves and hidden tables) stays on the graph until the new
        // fit/filter result exists. Curves are tracked by monotonic Graph::curveKey() because
        // Fit::addConfidenceAndPredictionBands() may delete and re-add same-named band curves
        // (whose QwtPlotCurve* address could otherwise be reused by the allocator).
        for (int i = 0; i < g->curves(); ++i)
            beforeKeys.append(g->curveKey(i));
        srcCurvePtr = g->curve(srcCurve);

        //! Text of the legend line of a curve (empty without one).
        auto legendLabelOf = [g](int curveIndex) -> QString {
            Legend *leg = g->legend();
            if (!leg || curveIndex < 0)
                return QString();
            const QStringList legLines = leg->text().split(QLatin1Char('\n'));
            for (const QString &ln : legLines) {
                for (const char *token : { "\\c{%1}", "\\p{%1}", "\\l(%1)" }) {
                    const QString prefix = QString::fromLatin1(token).arg(curveIndex + 1);
                    if (ln.startsWith(prefix))
                        return ln.mid(prefix.length());
                }
            }
            return QString();
        };

        // Curve of this link with the given title. After the user deleted it, a newer analysis may
        // have drawn a curve with the same title: that one belongs to the link of the newer one.
        auto ownCurve = [&](const QString &title) -> QwtPlotCurve * {
            int free = 0;
            for (int i = 0; i < g->curves(); ++i) {
                if (g->plotItem(i) && g->plotItem(i)->title().text() == title)
                    ++free;
            }
            for (const RecalcLink &other : d_links) {
                if (other.graph == g && other.id > link.id
                    && (other.outCurveTitle == title || other.extraCurveTitles.contains(title)))
                    --free;
            }
            return !title.isEmpty() && free > 0 ? g->curve(title) : nullptr;
        };

        oldOutTitle = link.outCurveTitle;
        QwtPlotCurve *oldOutCurve = ownCurve(oldOutTitle);
        outDeleted = link.drawn && !oldOutTitle.isEmpty() && !oldOutCurve;
        if (oldOutCurve == srcCurvePtr)
            oldOutCurve = nullptr; // never delete the source
        if (oldOutCurve) {
            const int oldIdx = indexOfCurvePtr(g, oldOutCurve);
            if (oldIdx >= 0)
                oldOutKey = g->curveKey(oldIdx);
            if (auto *oldDc = dynamic_cast<DataCurve *>(oldOutCurve))
                oldOutTable = oldDc->table();
            if (oldOutTable)
                oldDataTable = oldOutTable->name();
            savedPen = oldOutCurve->pen();
            hasSavedPen = true;
            oldLegendLabel = legendLabelOf(oldIdx);
        }
        for (const QString &extraTitle : link.extraCurveTitles) {
            QwtPlotCurve *ec = ownCurve(extraTitle);
            if (!ec && link.drawn && !extraTitle.isEmpty())
                oldExtras.append({ extraTitle, QPen(), QString(), true });
            if (ec && ec != srcCurvePtr && ec != oldOutCurve) {
                const int eIdx = indexOfCurvePtr(g, ec);
                if (eIdx >= 0) {
                    const long eKey = g->curveKey(eIdx);
                    const auto *eDc = dynamic_cast<DataCurve *>(ec);
                    if (oldDataTable.isEmpty() && eDc && eDc->table())
                        oldDataTable = eDc->table()->name();
                    if (!oldExtraKeys.contains(eKey)) {
                        oldExtraKeys.append(eKey);
                        oldExtras.append({ extraTitle, ec->pen(), legendLabelOf(eIdx), false });
                    }
                }
            }
            static const QStringList bandSuffixes = { QStringLiteral("_PredUpper"),
                                                      QStringLiteral("_PredLower"),
                                                      QStringLiteral("_ConfUpper"),
                                                      QStringLiteral("_ConfLower") };
            for (const QString &sfx : bandSuffixes) {
                if (extraTitle.endsWith(sfx) && extraTitle.size() > sfx.size()) {
                    const QString base = extraTitle.left(extraTitle.size() - sfx.size());
                    if (!oldExtraBandBases.contains(base))
                        oldExtraBandBases.append(base);
                    break;
                }
            }
        }
    }

    QStringList fitParamNames;
    std::vector<double> fitVals;
    std::vector<double> fitErrs;
    double fitR2 = 0.0;
    double fitChi2 = std::numeric_limits<double>::quiet_NaN();
    int fitDof = -1;
    double fitRss = std::numeric_limits<double>::quiet_NaN();
    QString summaryBoxText;

    QString errMsg = tr("The fit/filter could not be computed for curve \"%1\" "
                        "(not enough valid data or invalid settings).")
                             .arg(srcCurve.isEmpty() ? link.srcCurveTitle : srcCurve);

    double integArea = std::numeric_limits<double>::quiet_NaN();
    double integFrom = 0.0;
    double integTo = 0.0;
    int integPts = 0;
    bool hasIntegResult = false;
    std::vector<double> diffOutX;
    std::vector<double> diffOutY;
    std::vector<double> interpOutX;
    std::vector<double> interpOutY;
    std::vector<double> smoothOutX;
    std::vector<double> smoothOutY;
    const bool allowNoCurve = worksheetOnly
            || (link.op == OpIntegrate
                && !link.params.value(QStringLiteral("plotResult"), false).toBool())
            || (link.op == OpDifferentiate);

    const QString wsXCol = link.params.value(QStringLiteral("xCol")).toString();
    const QString wsYCol = link.params.value(QStringLiteral("yCol")).toString();
    const int wsStartRow = link.params.value(QStringLiteral("startRow"), 0).toInt();
    const int wsEndRow = link.params.value(QStringLiteral("endRow"), -1).toInt();
    // X window of a worksheet link: the stored range, or every X when the link was saved with
    // an automatic (full) range (N1-05). readTableXYData() keeps only xFrom <= x <= xTo, so the
    // automatic range must be open on both sides, not [0, 0].
    double wsXLo = -std::numeric_limits<double>::infinity();
    double wsXHi = std::numeric_limits<double>::infinity();
    if (link.params.contains(QStringLiteral("xFrom")) && link.params.contains(QStringLiteral("xTo"))) {
        const double lo = link.params.value(QStringLiteral("xFrom")).toDouble();
        const double hi = link.params.value(QStringLiteral("xTo")).toDouble();
        if (lo < hi) {
            wsXLo = lo;
            wsXHi = hi;
        }
    }

    // X range of a graph link. Without a stored range all of the curve is used, not the part that
    // happens to be chosen with the graph's data selectors at the moment.
    double xFrom = link.params.value(QStringLiteral("xFrom")).toDouble();
    double xTo = link.params.value(QStringLiteral("xTo")).toDouble();
    bool hasRange = link.params.contains(QStringLiteral("xFrom"))
            && link.params.contains(QStringLiteral("xTo")) && xFrom < xTo;
    if (!hasRange && g && g->rangeSelectorsEnabled()) {
        const PlotCurve::DataBounds all = PlotCurve::dataBounds(srcCurvePtr);
        xFrom = all.minX;
        xTo = all.maxX;
        hasRange = xFrom < xTo;
    }

    // The worksheet of a filtered signal is a normal window that the user may have extended or
    // plotted elsewhere: it stays and gets the new data, as long as it has the two result columns.
    Table *signalTable = nullptr;
    const bool isSignalOp = (link.op == OpIIRFilter || link.op == OpSavGolDeriv
                             || link.op == OpWaveletDenoise);
    if (isSignalOp && oldOutTable && oldOutTable != srcTbl && oldOutTable->numCols() >= 2
        && oldOutTable->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric
        && oldOutTable->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric) {
        auto *oldDc = static_cast<DataCurve *>(g->curve(oldOutTitle));
        if (oldDc->xColumnName() == oldOutTable->colName(0)
            && oldDc->title().text() == oldOutTable->colName(1))
            signalTable = oldOutTable;
    }

    // The user deleted every curve of the result and there is no sheet or text box to update. The
    // link stays, because Undo may bring the curves back. A filtered signal is only its curve.
    if (outDeleted && oldExtraKeys.isEmpty()
        && (isSignalOp
            || (!link.resultTable && !link.plotTable
                && !(link.summaryMarkerId >= 0
                     && g->textMarkerKeys().contains(link.summaryMarkerId)))))
        return true;

    static const QStringList kBandCurveSuffixes = { QStringLiteral("_PredUpper"),
                                                  QStringLiteral("_PredLower"),
                                                  QStringLiteral("_ConfUpper"),
                                                  QStringLiteral("_ConfLower") };
    auto bandSuffix = [](const QString &title) -> QString {
        for (const QString &sfx : kBandCurveSuffixes) {
            if (title.endsWith(sfx) && title.size() > sfx.size())
                return sfx;
        }
        return QString();
    };

    std::function<void()> discardRunCurves; // removes the curves drawn since beforeKeys
    std::unique_ptr<Fit> linkFit;
    // Runs the fit of the link and takes over its results. A link made by this version has the
    // settings of the first fit in params["fit"]; an older one is run with the defaults.
    auto runFit = [&](const std::function<std::unique_ptr<Fit>()> &make, int defaultPoints,
                      int minPoints) -> bool {
        const QVariantMap settings = link.params.value(QStringLiteral("fit")).toMap();
        auto prepare = [&](bool freshStart) -> std::unique_ptr<Fit> {
            std::unique_ptr<Fit> f = make();
            f->setSilent(true);
            f->setProperty("_tg_skip_poly_legend", true);
            if (!g)
                f->suppressCurveOutput(true);
            const bool dataOk = !g ? f->setDataFromTable(srcTbl, wsXCol, wsYCol, wsStartRow,
                                                         wsEndRow, wsXLo, wsXHi)
                    : hasRange     ? f->setDataFromCurve(srcCurve, xFrom, xTo)
                                   : f->setDataFromCurve(srcCurve);
            if (!dataOk || f->error())
                return nullptr;
            if (auto *peakFit = dynamic_cast<MultiPeakFit *>(f.get())) {
                const double prominence =
                        link.params.value(QStringLiteral("prominence"), 0.08).toDouble();
                if (link.params.value(QStringLiteral("autoCount")).toBool())
                    peakFit->autoDetectAndUpdateNumPeaks(
                            link.params.value(QStringLiteral("maxPeaks"), 10).toInt(), prominence);
                else
                    peakFit->autoDetectPeaks(peakFit->peaks(), prominence);
            }
            f->setOutputPrecision(app->fit_output_precision);
            const double confLevel =
                    link.params.value(QStringLiteral("confLevel"), 0.95).toDouble();
            if (link.params.value(QStringLiteral("confBand"), false).toBool())
                f->enableConfidenceBand(true, confLevel);
            if (link.params.value(QStringLiteral("predBand"), false).toBool())
                f->enablePredictionBand(true, confLevel);
            if (settings.isEmpty()) {
                f->guessInitialValues();
                f->scaleErrors(link.params.value(QStringLiteral("scaleErrors"),
                                                 app->fit_scale_errors)
                                       .toBool());
                f->generateFunction(
                        link.params.value(QStringLiteral("generateFunction"), true).toBool(),
                        std::max(minPoints, link.params.value(QStringLiteral("points"),
                                                              defaultPoints)
                                                    .toInt()));
            } else if (!f->applySettings(settings, freshStart)) {
                return nullptr;
            }
            return f;
        };

        linkFit = prepare(false);
        if (!linkFit)
            return false;
        linkFit->fit();

        // The stored start values fit the data of that time. When the fit is no longer good with
        // them (the data moved, a file with other data was read in), values guessed from the data
        // are tried as well and kept if they lead to a better fit.
        if (settings.contains(QStringLiteral("start"))) {
            const bool failed = !(linkFit->chiSquare() >= 0.0);
            const double r2 = settings.value(QStringLiteral("r2"), qQNaN()).toDouble();
            if (failed
                || (std::isfinite(r2)
                    && (!linkFit->converged() || linkFit->rSquare() < r2 - 0.1))) {
                std::unique_ptr<Fit> trial = prepare(true);
                if (trial) {
                    trial->suppressCurveOutput(true);
                    trial->fit();
                }
                if (trial && trial->converged() && trial->chiSquare() >= 0.0
                    && (failed || trial->chiSquare() < linkFit->chiSquare())) {
                    discardRunCurves();
                    linkFit = prepare(true);
                    linkFit->fit();
                }
            }
        }

        fitParamNames = linkFit->parameterNames();
        fitVals = linkFit->results();
        fitErrs = linkFit->errors();
        fitR2 = linkFit->rSquare();
        fitChi2 = linkFit->reducedChiSquare();
        fitDof = linkFit->degreesOfFreedom();
        fitRss = linkFit->rss();
        if (link.params.value(QStringLiteral("plotBaseline")).toBool()
            && linkFit->chiSquare() >= 0.0) {
            if (auto *peakFit = dynamic_cast<MultiPeakFit *>(linkFit.get()))
                peakFit->insertBaselineCurve();
        }
        const QString legendText = link.params.value(QStringLiteral("legendText")).toString();
        const auto *peakFit = dynamic_cast<MultiPeakFit *>(linkFit.get());
        if (peakFit && legendText == QLatin1String("peaks")) {
            summaryBoxText = peakFit->peakSummaryBoxText();
        } else if (link.params.contains(QStringLiteral("legendText"))) {
            // PolynomialFit writes the details of the fit too when results go to the graph
            QScopedValueRollback<bool> details(
                    app->pasteFitResultsToPlot,
                    legendText == QLatin1String("details"));
            summaryBoxText = linkFit->legendInfo();
        } else {
            summaryBoxText = linkFit->formatFitSummaryBoxText();
        }
        return true;
    };

    auto runOp = [&]() -> bool {
    struct NonInteractiveScopeGuard
    {
        QVariant prev;
        bool active = false;
        NonInteractiveScopeGuard()
        {
            if (qApp) {
                prev = qApp->property("torigraph_noninteractive");
                qApp->setProperty("torigraph_noninteractive", true);
                active = true;
            }
        }
        ~NonInteractiveScopeGuard()
        {
            if (active && qApp)
                qApp->setProperty("torigraph_noninteractive", prev);
        }
        NonInteractiveScopeGuard(const NonInteractiveScopeGuard &) = delete;
        NonInteractiveScopeGuard &operator=(const NonInteractiveScopeGuard &) = delete;
    } nonInteractiveGuard;

    const bool storedFit = link.params.contains(QStringLiteral("fit"));
    switch (link.op) {
    case OpLinearFit:
        return runFit(
                [&]() {
                    std::unique_ptr<LinearFit> fitter(new LinearFit(app, g));
                    fitter->setApparentFit(
                            link.params.value(QStringLiteral("apparent"), false).toBool());
                    return fitter;
                },
                app->d_2_linear_fit_points ? 2 : app->fitPoints, 2);
    case OpPolyFit:
        return runFit(
                [&]() {
                    const int order =
                            std::max(1, link.params.value(QStringLiteral("order"), 2).toInt());
                    return std::unique_ptr<Fit>(new PolynomialFit(
                            app, g, order,
                            link.params.value(QStringLiteral("showFormula"), false).toBool()));
                },
                app->fitPoints, 2);
    case OpNonLinearBuiltIn:
        return runFit(
                [&]() -> std::unique_ptr<Fit> {
                    const QString model =
                            link.params.value(QStringLiteral("model"), QStringLiteral("GaussAmp"))
                                    .toString();
                    if (storedFit) {
                        if (std::unique_ptr<Fit> engine = createDialogFitter(app, g, model))
                            return engine;
                    }
                    std::unique_ptr<NonLinearFit> fitter(new NonLinearFit(app, g));
                    if (!fitter->setBuiltInModel(model)) {
                        const QString formula =
                                link.params.value(QStringLiteral("formula")).toString();
                        const QStringList names =
                                link.params.value(QStringLiteral("paramNames")).toStringList();
                        if (!formula.isEmpty() && !names.isEmpty()) {
                            fitter->setParametersList(names);
                            fitter->setFormula(formula);
                        } else {
                            fitter->setBuiltInModel(QStringLiteral("GaussAmp"));
                        }
                    }
                    return fitter;
                },
                app->fitPoints, 20);
    case OpMultiPeakFit:
        return runFit(
                [&]() -> std::unique_ptr<Fit> {
                    const auto profile = static_cast<MultiPeakFit::PeakProfile>(
                            link.params.value(QStringLiteral("profile"), int(MultiPeakFit::Gauss))
                                    .toInt());
                    if (link.params.value(QStringLiteral("singlePeak")).toBool()) {
                        if (profile == MultiPeakFit::Lorentz)
                            return std::unique_ptr<Fit>(new LorentzFit(app, g));
                        return std::unique_ptr<Fit>(new GaussFit(app, g));
                    }
                    std::unique_ptr<MultiPeakFit> fitter(new MultiPeakFit(
                            app, g, profile,
                            std::max(1, link.params.value(QStringLiteral("peaks"), 2).toInt())));
                    fitter->enablePeakCurves(
                            link.params.value(QStringLiteral("peakCurves"), false).toBool());
                    if (storedFit)
                        fitter->setPeakCurvesColor(app->peakCurvesColor);
                    if (link.params.contains(QStringLiteral("baselineMode"))) {
                        fitter->setLorentzFraction(
                                link.params.value(QStringLiteral("voigtMu")).toDouble());
                        fitter->setPearsonShape(
                                link.params.value(QStringLiteral("pearsonM")).toDouble());
                        fitter->setAsymmetryFactor(
                                link.params.value(QStringLiteral("asymAlpha")).toDouble());
                        fitter->setTailFactor(
                                link.params.value(QStringLiteral("tailTau")).toDouble());
                        fitter->setBaselineMode(static_cast<MultiPeakFit::BaselineMode>(
                                link.params.value(QStringLiteral("baselineMode")).toInt()));
                    }
                    return fitter;
                },
                200, 50);
    case OpSmooth: {
        int method = link.params
                             .value(QStringLiteral("method"), int(SmoothFilter::SavitzkyGolay))
                             .toInt();
        std::unique_ptr<SmoothFilter> sf;
        if (g) {
            // The X range chosen in the dialog is part of the link (N1-07); without one the
            // whole curve is smoothed.
            sf.reset(hasRange
                             ? new SmoothFilter(app, g, srcCurve, xFrom, xTo, method)
                             : new SmoothFilter(app, g, srcCurve, method));
        } else {
            sf.reset(new SmoothFilter(app, method));
            sf->setDataFromTable(srcTbl, wsXCol, wsYCol, wsStartRow, wsEndRow, wsXLo, wsXHi);
            sf->setPlotResult(false);
        }
        sf->setSilent(true);
        if (sf->error())
            return false;
        int pts = std::max(1, link.params.value(QStringLiteral("points"), 5).toInt());
        if (method == int(SmoothFilter::SavitzkyGolay)) {
            int rightPts = link.params.contains(QStringLiteral("rightPoints"))
                    ? std::max(0, link.params.value(QStringLiteral("rightPoints")).toInt())
                    : std::max(1, pts / 2);
            int leftPts = link.params.contains(QStringLiteral("leftPoints"))
                    ? std::max(0, link.params.value(QStringLiteral("leftPoints")).toInt())
                    : rightPts;
            // same steps and limits as in the dialog
            sf->setPolynomOrder(0);
            sf->setSmoothPoints(rightPts, leftPts);
            sf->setPolynomOrder(std::clamp(link.params.value(QStringLiteral("polyOrder"), 2).toInt(),
                                           0, leftPts + rightPts));
        } else if (method == int(SmoothFilter::LOWESS)) {
            sf->setLowessSpan(
                    std::clamp(link.params.value(QStringLiteral("lowessSpan"), 0.2).toDouble(), 0.01, 1.0));
        } else if (method == int(SmoothFilter::Whittaker)) {
            sf->setWhittakerLambda(
                    std::max(0.01, link.params.value(QStringLiteral("whittakerLambda"), 100.0).toDouble()));
        } else {
            sf->setSmoothPoints(std::max(1, pts), 0);
        }
        if (!sf->run())
            return false;
        if (!g) {
            smoothOutX = sf->lastOutputX();
            smoothOutY = sf->lastOutputY();
        }
        break;
    }
    case OpNormalize: {
        if (!g || !createNormalizedCurveOnGraph(app, g, srcCurve, link.params))
            return false;
        break;
    }
    case OpDifferentiate: {
        std::unique_ptr<Differentiation> diff;
        if (g) {
            diff.reset(hasRange
                               ? new Differentiation(app, g, srcCurve, xFrom, xTo)
                               : new Differentiation(app, g, srcCurve));
        } else {
            diff.reset(new Differentiation(app, static_cast<Graph *>(nullptr)));
            diff->setDataFromTable(srcTbl, wsXCol, wsYCol, wsStartRow, wsEndRow, wsXLo, wsXHi);
        }
        diff->setSilent(true);
        diff->setPlotResult(false);
        if (diff->error() || !diff->run())
            return false;
        diffOutX = diff->lastOutputX();
        diffOutY = diff->lastOutputY();
        break;
    }
    case OpRobustFit: {
        int method = link.params
                             .value(QStringLiteral("method"),
                                    int(PiecewiseAndRobustFit::TukeyBisquare))
                             .toInt();
        double tau = link.params.value(QStringLiteral("quantileTau"), 0.5).toDouble();
        auto res = PiecewiseAndRobustFit::fitRobustOrQuantileLinear(
                app, g, srcCurve,
                static_cast<PiecewiseAndRobustFit::RobustMethod>(method), tau, false);
        auto cleanupFailedCurve = [&](QwtPlotCurve *fc) {
            if (!fc || !g)
                return;
            Table *hidTbl = nullptr;
            if (auto *dc = dynamic_cast<DataCurve *>(fc))
                hidTbl = dc->table();
            for (int ci = 0; ci < g->curves(); ++ci) {
                if (g->curve(ci) == fc) {
                    g->removeCurve(ci);
                    break;
                }
            }
            if (hidTbl && app && !hidTbl->isVisible()) {
                bool stillUsed = false;
                for (MyWidget *w : app->windowsList()) {
                    auto *mlw = qobject_cast<MultiLayer *>(w);
                    if (!mlw)
                        continue;
                    for (Graph *lg : mlw->layersList()) {
                        if (!lg)
                            continue;
                        for (int ci = 0; ci < lg->curves(); ++ci) {
                            if (auto *dc2 = dynamic_cast<DataCurve *>(lg->curve(ci))) {
                                if (dc2->table() == hidTbl) {
                                    stillUsed = true;
                                    break;
                                }
                            }
                        }
                        if (stillUsed)
                            break;
                    }
                    if (stillUsed)
                        break;
                }
                if (!stillUsed) {
                    hidTbl->askOnCloseEvent(false);
                    app->closeWindow(hidTbl);
                }
            }
        };
        auto copyReportTable = [](Table *dst, Table *srcRep) {
            if (!dst || !srcRep)
                return;
            const int rc = srcRep->numRows();
            const int cc = srcRep->numCols();
            dst->setNumRows(rc);
            dst->setNumCols(cc);
            for (int c = 0; c < cc; ++c) {
                dst->setColName(c, srcRep->colLabel(c));
                Column *srcCol = srcRep->column(c);
                Column *dstCol = dst->column(c);
                if (srcCol && dstCol) {
                    if (dstCol->columnMode() != srcCol->columnMode())
                        dstCol->setColumnMode(srcCol->columnMode());
                    dstCol->setLongName(srcCol->longName());
                    dstCol->setUnits(srcCol->units());
                    dstCol->copy(srcCol);
                } else {
                    for (int r = 0; r < rc; ++r)
                        dst->setText(r, c, srcRep->text(r, c));
                }
            }
        };
        if (!res.converged || !res.fittedCurve) {
            if (res.fittedCurve)
                cleanupFailedCurve(res.fittedCurve);
            if (res.reportTable && res.reportTable != link.resultTable.data()) {
                res.reportTable->askOnCloseEvent(false);
                app->closeWindow(res.reportTable);
            }
            return false;
        }
        if (res.reportTable) {
            if (link.resultTable == srcTbl)
                link.resultTable.clear();
            if (!link.resultTable && !link.drawn) {
                link.resultTable = res.reportTable;
            } else if (res.reportTable != link.resultTable.data()) {
                // (without a sheet of the first run, which the user has closed, none is opened)
                copyReportTable(link.resultTable.data(), res.reportTable);
                res.reportTable->askOnCloseEvent(false);
                app->closeWindow(res.reportTable);
            }
        }
        break;
    }
    case OpPiecewiseFit: {
        int segments = std::clamp(
                link.params
                        .value(QStringLiteral("segments"),
                               link.params.value(QStringLiteral("numSegments"), 2))
                        .toInt(),
                2, 3);
        auto res = PiecewiseAndRobustFit::fitPiecewiseLinear(app, g, srcCurve, segments, false);
        auto cleanupFailedCurve = [&](QwtPlotCurve *fc) {
            if (!fc || !g)
                return;
            Table *hidTbl = nullptr;
            if (auto *dc = dynamic_cast<DataCurve *>(fc))
                hidTbl = dc->table();
            for (int ci = 0; ci < g->curves(); ++ci) {
                if (g->curve(ci) == fc) {
                    g->removeCurve(ci);
                    break;
                }
            }
            if (hidTbl && app && !hidTbl->isVisible()) {
                bool stillUsed = false;
                for (MyWidget *w : app->windowsList()) {
                    auto *mlw = qobject_cast<MultiLayer *>(w);
                    if (!mlw)
                        continue;
                    for (Graph *lg : mlw->layersList()) {
                        if (!lg)
                            continue;
                        for (int ci = 0; ci < lg->curves(); ++ci) {
                            if (auto *dc2 = dynamic_cast<DataCurve *>(lg->curve(ci))) {
                                if (dc2->table() == hidTbl) {
                                    stillUsed = true;
                                    break;
                                }
                            }
                        }
                        if (stillUsed)
                            break;
                    }
                    if (stillUsed)
                        break;
                }
                if (!stillUsed) {
                    hidTbl->askOnCloseEvent(false);
                    app->closeWindow(hidTbl);
                }
            }
        };
        auto copyReportTable = [](Table *dst, Table *srcRep) {
            if (!dst || !srcRep)
                return;
            const int rc = srcRep->numRows();
            const int cc = srcRep->numCols();
            dst->setNumRows(rc);
            dst->setNumCols(cc);
            for (int c = 0; c < cc; ++c) {
                dst->setColName(c, srcRep->colLabel(c));
                Column *srcCol = srcRep->column(c);
                Column *dstCol = dst->column(c);
                if (srcCol && dstCol) {
                    if (dstCol->columnMode() != srcCol->columnMode())
                        dstCol->setColumnMode(srcCol->columnMode());
                    dstCol->setLongName(srcCol->longName());
                    dstCol->setUnits(srcCol->units());
                    dstCol->copy(srcCol);
                } else {
                    for (int r = 0; r < rc; ++r)
                        dst->setText(r, c, srcRep->text(r, c));
                }
            }
        };
        if (!res.converged || !res.fittedCurve) {
            if (res.fittedCurve)
                cleanupFailedCurve(res.fittedCurve);
            if (res.reportTable && res.reportTable != link.resultTable.data()) {
                res.reportTable->askOnCloseEvent(false);
                app->closeWindow(res.reportTable);
            }
            return false;
        }
        if (res.reportTable) {
            if (link.resultTable == srcTbl)
                link.resultTable.clear();
            if (!link.resultTable && !link.drawn) {
                link.resultTable = res.reportTable;
            } else if (res.reportTable != link.resultTable.data()) {
                // (without a sheet of the first run, which the user has closed, none is opened)
                copyReportTable(link.resultTable.data(), res.reportTable);
                res.reportTable->askOnCloseEvent(false);
                app->closeWindow(res.reportTable);
            }
        }
        break;
    }
    case OpIIRFilter: {
        int design = link.params
                             .value(QStringLiteral("design"), int(AdvancedSignalProc::Butterworth))
                             .toInt();
        int pass = link.params.value(QStringLiteral("pass"), int(AdvancedSignalProc::LowPass))
                           .toInt();
        int order = std::clamp(link.params.value(QStringLiteral("order"), 4).toInt(), 1, 12);
        double fLow = link.params.value(QStringLiteral("cutoffLowHz"), 10.0).toDouble();
        double fHigh = link.params.value(QStringLiteral("cutoffHighHz"), 25.0).toDouble();
        bool zeroPhase = link.params.value(QStringLiteral("zeroPhase"), true).toBool();
        double rippleDb = link.params.value(QStringLiteral("rippleDb"), 1.0).toDouble();
        if (!AdvancedSignalProc::iirFilter(
                    app, g, srcCurve, static_cast<AdvancedSignalProc::IirDesign>(design),
                    static_cast<AdvancedSignalProc::PassType>(pass), order, fLow, fHigh,
                    zeroPhase, rippleDb, signalTable)) {
            return false;
        }
        break;
    }
    case OpSavGolDeriv: {
        int derivOrder = std::clamp(link.params.value(QStringLiteral("derivOrder"), 1).toInt(), 1, 4);
        int windowPoints = std::max(3, link.params.value(QStringLiteral("windowPoints"), 9).toInt());
        int polyOrder = std::max(1, link.params.value(QStringLiteral("polyOrder"), 3).toInt());
        if (!AdvancedSignalProc::savitzkyGolayDerivative(app, g, srcCurve, derivOrder, windowPoints,
                                                         polyOrder, signalTable)) {
            return false;
        }
        break;
    }
    case OpWaveletDenoise: {
        int wtype = link.params
                            .value(QStringLiteral("wavelet"), int(AdvancedSignalProc::Daubechies4))
                            .toInt();
        int levels = std::clamp(link.params.value(QStringLiteral("levels"), 4).toInt(), 1, 10);
        bool soft = link.params.value(QStringLiteral("softThreshold"), true).toBool();
        double scale = link.params.value(QStringLiteral("thresholdScale"), 1.0).toDouble();
        if (!AdvancedSignalProc::waveletDenoiseDWT(
                    app, g, srcCurve, static_cast<AdvancedSignalProc::WaveletType>(wtype), levels,
                    soft, scale, signalTable)) {
            return false;
        }
        break;
    }
    case OpInterpolate: {
        int method = std::clamp(link.params.value(QStringLiteral("method"), 0).toInt(), 0, 2);
        int pts = std::max(3, link.params.value(QStringLiteral("points"), 1000).toInt());
        std::unique_ptr<Interpolation> interp;
        if (g) {
            interp.reset(hasRange
                                 ? new Interpolation(app, g, srcCurve, xFrom, xTo, method)
                                 : new Interpolation(app, g, srcCurve, method));
        } else {
            interp.reset(new Interpolation(app, method));
            interp->setDataFromTable(srcTbl, wsXCol, wsYCol, wsStartRow, wsEndRow, wsXLo, wsXHi);
            interp->setPlotResult(false);
        }
        interp->setSilent(true);
        if (interp->error())
            return false;
        interp->setOutputPoints(pts);
        if (!interp->run())
            return false;
        if (!g) {
            interpOutX = interp->lastOutputX();
            interpOutY = interp->lastOutputY();
        }
        break;
    }
    case OpIntegrate: {
        int method = std::clamp(link.params.value(QStringLiteral("method"), 0).toInt(), 0, 2);
        bool plotRes = g && link.params.value(QStringLiteral("plotResult"), false).toBool();
        std::unique_ptr<Integration> integ;
        if (g) {
            integ.reset(hasRange
                                ? new Integration(app, g, srcCurve, xFrom, xTo)
                                : new Integration(app, g, srcCurve));
        } else {
            integ.reset(new Integration(app, static_cast<Graph *>(nullptr)));
            integ->setDataFromTable(srcTbl, wsXCol, wsYCol, wsStartRow, wsEndRow, wsXLo, wsXHi);
        }
        integ->setSilent(true);
        integ->setMethod(static_cast<Integration::InterpolationMethod>(method));
        integ->setPlotResult(plotRes);
        if (integ->error() || !integ->run())
            return false;
        integArea = integ->result();
        integPts = integ->dataSize();
        if (!integ->x().empty()) {
            integFrom = integ->x().front();
            integTo = integ->x().back();
        }
        hasIntegResult = std::isfinite(integArea);
        summaryBoxText = QStringLiteral("%1 = %2").arg(tr("Area"),
                                                       QLocale().toString(integArea, 'g', 6));
        break;
    }
    }
    return true;
    };

    // True if any curve on any graph in the project (other than `ignore`) or another link uses table t.
    auto tableStillUsed = [&](Table *t, const QList<QwtPlotCurve *> &ignore) -> bool {
        if (!t)
            return false;
        for (const RecalcLink &other : d_links) {
            if (other.id == link.id)
                continue;
            if (other.srcTable == t || other.resultTable == t || other.plotTable == t)
                return true;
        }
        if (app) {
            for (MyWidget *mw : app->windowsList()) {
                auto *ml = qobject_cast<MultiLayer *>(mw);
                if (!ml)
                    continue;
                for (Graph *lg : ml->layersList()) {
                    if (!lg)
                        continue;
                    for (int i = 0; i < lg->curves(); ++i) {
                        QwtPlotCurve *c = lg->curve(i);
                        if (!c || (lg == g && ignore.contains(c)))
                            continue;
                        if (auto *dc = dynamic_cast<DataCurve *>(c)) {
                            if (dc->table() == t)
                                return true;
                        }
                    }
                }
            }
        }
        for (int i = 0; i < g->curves(); ++i) {
            QwtPlotCurve *c = g->curve(i);
            if (!c || ignore.contains(c))
                continue;
            if (auto *dc = dynamic_cast<DataCurve *>(c)) {
                if (dc->table() == t)
                    return true;
            }
        }
        return false;
    };

    // Removes a curve of the graph by key and closes its hidden table if nothing else uses
    // it. protectedTables are never closed (tables of the new output).
    auto retireCurveByKey = [&](long key, const QList<Table *> &protectedTables,
                                bool autoSignalTable) {
        if (key < 0)
            return;
        const int idx = g->curveIndex(key);
        if (idx < 0)
            return; // already gone (e.g., replaced in-place by insertBandCurve)
        QwtPlotCurve *c = g->curve(idx);
        Table *bt = nullptr;
        if (auto *dc = dynamic_cast<DataCurve *>(c))
            bt = dc->table();
        g->removeCurve(idx);
        if (bt && bt != srcTbl && bt != link.resultTable.data() && !protectedTables.contains(bt)
            && (app->hidden(bt) || autoSignalTable) && !tableStillUsed(bt, QList<QwtPlotCurve *>())) {
            bt->askOnCloseEvent(false);
            app->closeWindow(bt);
        }
    };

    discardRunCurves = [&]() {
        for (int i = g ? g->curves() - 1 : -1; i >= 0; --i) {
            const long key = g->curveKey(i);
            if (!beforeKeys.contains(key))
                retireCurveByKey(key, QList<Table *>(), false);
        }
    };

    const bool opOk = runOp();

    // Curves created by this run (key diff, in graph order).
    QList<QwtPlotCurve *> addedCurves;
    QVector<long> addedKeys;
    if (g) {
        for (int i = 0; i < g->curves(); ++i) {
            const long key = g->curveKey(i);
            QwtPlotCurve *c = g->curve(i);
            if (c && !beforeKeys.contains(key)) {
                addedCurves.append(c);
                addedKeys.append(key);
            }
        }
    }

    // Curves of the result that the user deleted are not drawn again (Undo of the deletion brings
    // the old one back). The result sheet and the text box still get the new values.
    QHash<int, QString> droppedExtras; // position in addedCurves -> title kept in the link
    if (opOk && g && !addedCurves.isEmpty()) {
        QVector<OldExtra> left = oldExtras;
        QVector<long> droppedKeys;
        for (int k = 1; k < addedCurves.size(); ++k) {
            const QString band = bandSuffix(addedCurves[k]->title().text());
            int old = 0;
            while (old < left.size() && bandSuffix(left[old].title) != band)
                ++old;
            if (old >= left.size())
                continue;
            const OldExtra previous = left.takeAt(old);
            if (previous.deleted) {
                droppedExtras.insert(k, previous.title);
                droppedKeys.append(addedKeys[k]);
                if (!band.isEmpty()) {
                    const QString base = addedCurves[k]->title().text().chopped(band.size());
                    g->removeShadedBandByTitle(base
                                               + (band.startsWith(QLatin1String("_Pred"))
                                                          ? QStringLiteral("_PredBand")
                                                          : QStringLiteral("_ConfBand")));
                }
            }
        }
        if (outDeleted) {
            const QwtPlotCurve *c = addedCurves.first();
            std::vector<double> &outX = link.op == OpInterpolate ? interpOutX : smoothOutX;
            std::vector<double> &outY = link.op == OpInterpolate ? interpOutY : smoothOutY;
            for (int i = 0; i < c->dataSize(); ++i) {
                const QPointF p = PlotCurve::dataPoint(c, i);
                outX.push_back(p.x());
                outY.push_back(p.y());
            }
            droppedKeys.append(addedKeys.first());
        }
        for (long key : droppedKeys) {
            addedCurves[addedKeys.indexOf(key)] = nullptr;
            retireCurveByKey(key, QList<Table *>(), false);
        }
        if (droppedKeys.size() == addedCurves.size()) {
            addedCurves.clear();
            addedKeys.clear();
        }
    }
    oldExtras.erase(std::remove_if(oldExtras.begin(), oldExtras.end(),
                                   [](const OldExtra &e) { return e.deleted; }),
                    oldExtras.end());

    QList<Table *> newTables;
    for (QwtPlotCurve *c : addedCurves) {
        if (auto *dc = dynamic_cast<DataCurve *>(c)) {
            if (dc->table() && !newTables.contains(dc->table()))
                newTables.append(dc->table());
        }
    }

    if (!opOk || (addedCurves.isEmpty() && !allowNoCurve && !signalTable && !outDeleted)) {
        // Failure: discard whatever the failed run left behind and keep the old output intact.
        if (g) {
            discardRunCurves();
            g->replot();
        }
        link.lastError = opOk ? tr("The operation produced no output curve for \"%1\".")
                                        .arg(srcCurve.isEmpty() ? link.srcCurveTitle : srcCurve)
                              : errMsg;
        return false;
    }

    auto syncXYResultTable = [](Table *dst, const std::vector<double> &xv,
                                const std::vector<double> &yv) {
        const int nPts = static_cast<int>(std::min(xv.size(), yv.size()));
        if (!dst || nPts <= 0 || dst->numCols() < 2)
            return;
        dst->setNumRows(nPts);
        const ScopedColumnFill fill(dst->columns());
        if (dst->column(0)) {
            if (dst->column(0)->columnMode() == SciDAVis::ColumnMode::DateTime) {
                for (int i = 0; i < nPts; ++i)
                    dst->column(0)->setDateTimeAt(
                            i, NumericDateTimeBaseFilter::axisDateTime(xv[size_t(i)]));
            } else {
                for (int i = 0; i < nPts; ++i)
                    dst->column(0)->setValueAt(i, xv[size_t(i)]);
            }
        }
        if (dst->column(1) && dst->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric) {
            for (int i = 0; i < nPts; ++i)
                dst->column(1)->setValueAt(i, yv[size_t(i)]);
        }
    };

    auto updateSummaryMarker = [&]() -> Legend * {
        if (!g || !g->plotWidget() || link.summaryMarkerId < 0 || summaryBoxText.isEmpty()
            || !g->textMarkerKeys().contains(link.summaryMarkerId))
            return nullptr;
        Legend *mrk = dynamic_cast<Legend *>(g->plotWidget()->marker(link.summaryMarkerId));
        if (mrk)
            mrk->setText(summaryBoxText);
        return mrk;
    };

    if (addedCurves.isEmpty()) {
        link.lastError.clear();
        updateSummaryMarker();
        // The derivative drawn on a graph of its own reads a hidden table: rewrite it so that
        // the derivative graph follows the source (N1-03).
        Table *safePlotTable =
                (link.plotTable && link.plotTable != srcTbl) ? link.plotTable.data() : nullptr;
        Table *safeResultTable =
                (link.resultTable && link.resultTable != srcTbl) ? link.resultTable.data() : nullptr;
        if (safePlotTable && link.op == OpDifferentiate && !diffOutX.empty())
            syncXYResultTable(safePlotTable, diffOutX, diffOutY);
        clearStaleMarker(safeResultTable);
        auto *peakFit = dynamic_cast<MultiPeakFit *>(linkFit.get());
        if (safeResultTable && peakFit
            && link.params.value(QStringLiteral("peakSummary")).toBool()) {
            peakFit->writePeakSummary(safeResultTable);
        } else if (safeResultTable && !fitVals.empty()) {
            updateFitSummaryTable(safeResultTable, fitParamNames, fitVals, fitErrs, fitR2,
                                  fitChi2, fitDof, fitRss);
        } else if (safeResultTable && hasIntegResult && safeResultTable->numCols() >= 2
                   && safeResultTable->numRows() >= 4) {
            if (safeResultTable->column(1)
                && safeResultTable->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric) {
                safeResultTable->column(1)->setValueAt(0, integArea);
                safeResultTable->column(1)->setValueAt(1, integFrom);
                safeResultTable->column(1)->setValueAt(2, integTo);
                safeResultTable->column(1)->setValueAt(3, double(integPts));
            }
        } else if (safeResultTable && link.op == OpDifferentiate && !diffOutX.empty()) {
            syncXYResultTable(safeResultTable, diffOutX, diffOutY);
        } else if (safeResultTable && link.op == OpInterpolate && !interpOutX.empty()) {
            syncXYResultTable(safeResultTable, interpOutX, interpOutY);
        } else if (safeResultTable && link.op == OpSmooth && !smoothOutX.empty()) {
            syncXYResultTable(safeResultTable, smoothOutX, smoothOutY);
        }
        if (signalTable)
            finalizeRecalcGraphLayout(g, nullptr, false, QPoint());
        if (g)
            g->replot();
        return true;
    }

    // Success: rebind any downstream chained links referencing the replaced output curve/table
    // before retiring the old curve so chains (e.g., Smooth -> Fit) stay connected.

    QwtPlotCurve *newPrimary = addedCurves.first(); // nullptr: deleted, only peaks or bands stay
    Table *newOutTable = nullptr;
    if (auto *newDc = dynamic_cast<DataCurve *>(newPrimary))
        newOutTable = newDc->table();

    QString primaryTitle = newPrimary ? newPrimary->title().text() : oldOutTitle;
    // Keep the title stable across recalculations: the requested title first, otherwise the
    // title of the output being replaced.
    const QString preferredTitle =
            !link.desiredOutTitle.isEmpty() ? link.desiredOutTitle : oldOutTitle;
    // The previous output is still on the graph here (it is retired below, after the downstream
    // links are rebound), so its title does not count as taken: it is being handed over.
    auto preferredTitleTaken = [&]() -> bool {
        for (int i = 0; i < g->curves(); ++i) {
            QwtPlotItem *it = g->plotItem(i);
            if (!it || it->title().text() != preferredTitle)
                continue;
            const long holderKey = g->curveKey(i);
            if ((holderKey == oldOutKey || oldExtraKeys.contains(holderKey))
                && !addedKeys.contains(holderKey))
                continue;
            return true;
        }
        return false;
    };
    if (!preferredTitle.isEmpty() && preferredTitle != primaryTitle && !preferredTitleTaken()
        && dynamic_cast<FunctionCurve *>(newPrimary) != nullptr) {
        newPrimary->setTitle(preferredTitle);
        primaryTitle = preferredTitle;
    }
    if (hasSavedPen && newPrimary)
        newPrimary->setPen(savedPen);

    if (oldOutTable && newOutTable && oldOutTable != newOutTable) {
        for (RecalcLink &other : d_links) {
            if (other.id == link.id)
                continue;
            if (other.srcTable == oldOutTable && other.graph == g
                && (other.srcCurveTitle == oldOutTitle || other.srcCurveTitle == primaryTitle)) {
                other.srcTable = newOutTable;
                other.srcCurveTitle = primaryTitle;
                connectLinkSources(other.graph.data(), newOutTable);
            }
        }
    }

    for (long eKey : oldExtraKeys) {
        if (!addedKeys.contains(eKey))
            retireCurveByKey(eKey, newTables, false);
    }
    if (oldOutKey >= 0 && !addedKeys.contains(oldOutKey))
        retireCurveByKey(oldOutKey, newTables, isSignalOp);
    for (const QString &oldBase : oldExtraBandBases) {
        if (!oldBase.isEmpty() && oldBase != srcCurve) {
            g->removeShadedBandByTitle(oldBase + QStringLiteral("_PredBand"));
            g->removeShadedBandByTitle(oldBase + QStringLiteral("_ConfBand"));
        }
    }
    // The new worksheet of the curves takes the name of the one that was closed above: the Undo
    // steps of the graph know the curves by it.
    if (newTables.size() == 1 && !oldDataTable.isEmpty() && !app->alreadyUsedName(oldDataTable)
        && !app->workbookHasName(oldDataTable)) {
        app->renameWindow(newTables.first(), oldDataTable);
        if (newPrimary)
            primaryTitle = newPrimary->title().text();
    }
    for (Table *t : newTables)
        t->setProperty(kDataSeqProperty, ++d_event_seq);

    link.outCurveTitle = primaryTitle;
    link.drawn = true;
    link.extraCurveTitles.clear();
    auto rename = [g](QwtPlotCurve *curve, const QString &title) {
        if (dynamic_cast<FunctionCurve *>(curve) && !g->curve(title))
            curve->setTitle(title);
    };
    QHash<int, QString> legendLabels; // curve index -> text of its legend line
    for (int k = 1; k < addedCurves.size(); ++k) {
        QwtPlotCurve *ec = addedCurves[k];
        if (!ec) {
            link.extraCurveTitles.append(droppedExtras.value(k));
            continue;
        }
        const QString band = bandSuffix(ec->title().text());
        if (!band.isEmpty())
            ec->setItemAttribute(QwtPlotItem::Legend, false);
        // The peaks follow each other in the same order as in the previous result.
        int old = 0;
        while (old < oldExtras.size() && bandSuffix(oldExtras[old].title) != band)
            ++old;
        QString label;
        if (old < oldExtras.size()) {
            const OldExtra previous = oldExtras.takeAt(old);
            ec->setPen(previous.pen);
            rename(ec, previous.title);
            label = previous.legendLabel;
        } else if (band.isEmpty()) {
            // A peak more than before: the next free number
            QString base = ec->title().text();
            while (!base.isEmpty() && base.back().isDigit())
                base.chop(1);
            int number = 1;
            while (g->curve(base + QString::number(number)))
                ++number;
            rename(ec, base + QString::number(number));
        }
        const QString ecTitle = ec->title().text();
        link.extraCurveTitles.append(ecTitle);
        if (band.isEmpty())
            legendLabels.insert(indexOfCurvePtr(g, ec), label.isEmpty() ? ecTitle : label);
    }
    link.lastError.clear();

    const QString targetLegendLabel =
            !oldLegendLabel.isEmpty() ? oldLegendLabel : preferredTitle;
    if (Legend *leg = g->legend()) {
        const int finalIdx = indexOfCurvePtr(g, newPrimary);
        const QString txt = leg->text();
        const bool trailingNl = txt.endsWith(QLatin1Char('\n'));
        const QString core = trailingNl ? txt.chopped(1) : txt;
        QStringList legLines = core.isEmpty() ? QStringList() : core.split(QLatin1Char('\n'));
        static const QRegularExpression kLegendTokenRx(
                QStringLiteral(R"(^(?:\\c\{(\d+)\}|\\p\{(\d+)\}|\\l\((\d+)\)))"));
        bool changed = false;

        // Strip any stale legend lines pointing to curves excluded from the legend (e.g.
        // CI/PI band curves) or out-of-range curve indices, and keep at most one line per
        // curve index for the recalculated primary curve.
        QStringList filteredLines;
        filteredLines.reserve(legLines.size());
        bool foundPrimaryLine = false;
        for (QString ln : legLines) {
            const QRegularExpressionMatch m = kLegendTokenRx.match(ln);
            if (m.hasMatch()) {
                int oneBased = -1;
                for (int cap = 1; cap <= 3; ++cap) {
                    if (!m.captured(cap).isEmpty()) {
                        oneBased = m.captured(cap).toInt();
                        break;
                    }
                }
                const int ci = oneBased - 1;
                if (ci >= 0 && ci < g->curves()) {
                    QwtPlotCurve *cv = g->curve(ci);
                    if (cv && !cv->testItemAttribute(QwtPlotItem::Legend)) {
                        changed = true;
                        continue;
                    }
                }
                if (legendLabels.contains(ci)) {
                    const QString rep = m.captured(0) + legendLabels.value(ci);
                    changed = changed || ln != rep;
                    ln = rep;
                }
                if (finalIdx >= 0 && ci == finalIdx) {
                    if (foundPrimaryLine) {
                        changed = true;
                        continue;
                    }
                    foundPrimaryLine = true;
                    if (!targetLegendLabel.isEmpty()) {
                        const QString rep = m.captured(0) + targetLegendLabel;
                        if (ln != rep) {
                            ln = rep;
                            changed = true;
                        }
                    }
                }
            }
            filteredLines.append(ln);
        }
        if (newPrimary && finalIdx >= 0 && !foundPrimaryLine && !targetLegendLabel.isEmpty()
            && newPrimary->testItemAttribute(QwtPlotItem::Legend)) {
            filteredLines.append(
                    QStringLiteral("\\c{%1}%2").arg(finalIdx + 1).arg(targetLegendLabel));
            changed = true;
        }
        if (changed) {
            QString updated = filteredLines.join(QLatin1Char('\n'));
            if (trailingNl && !updated.isEmpty())
                updated.append(QLatin1Char('\n'));
            leg->setText(updated);
        }
    }

    Legend *summaryBox = updateSummaryMarker();
    finalizeRecalcGraphLayout(g, summaryStaysInPlace(link.params) ? nullptr : summaryBox,
                              hasUserSummaryOrigin, userSummaryOrigin);

    Table *safeResultTable =
            (link.resultTable && link.resultTable != srcTbl) ? link.resultTable.data() : nullptr;
    if (safeResultTable && link.params.value(QStringLiteral("peakSummary")).toBool()) {
        clearStaleMarker(safeResultTable);
        if (auto *peakFit = dynamic_cast<MultiPeakFit *>(linkFit.get()))
            peakFit->writePeakSummary(safeResultTable);
    } else if (safeResultTable && !fitVals.empty()) {
        clearStaleMarker(safeResultTable);
        updateFitSummaryTable(safeResultTable, fitParamNames, fitVals, fitErrs, fitR2,
                              fitChi2, fitDof, fitRss);
    } else if (safeResultTable && hasIntegResult && safeResultTable->numCols() >= 2
               && safeResultTable->numRows() >= 4
               && safeResultTable->column(1)
               && safeResultTable->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric) {
        clearStaleMarker(safeResultTable);
        safeResultTable->column(1)->setValueAt(0, integArea);
        safeResultTable->column(1)->setValueAt(1, integFrom);
        safeResultTable->column(1)->setValueAt(2, integTo);
        safeResultTable->column(1)->setValueAt(3, double(integPts));
    } else if (safeResultTable && newPrimary && newPrimary->dataSize() > 0
               && (link.op == OpSmooth || link.op == OpDifferentiate || link.op == OpInterpolate)) {
        clearStaleMarker(safeResultTable);
        const int nPts = newPrimary->dataSize();
        std::vector<double> xv(static_cast<size_t>(nPts), 0.0);
        std::vector<double> yv(static_cast<size_t>(nPts), 0.0);
        for (int i = 0; i < nPts; ++i) {
            const QPointF p = PlotCurve::dataPoint(newPrimary, i);
            xv[size_t(i)] = p.x();
            yv[size_t(i)] = p.y();
        }
        syncXYResultTable(safeResultTable, xv, yv);
    } else if (safeResultTable) {
        clearStaleMarker(safeResultTable);
    }

    g->replot();
    return true;
}

namespace {
//! Keep the badge in a corner of the plot area that no legend or note occupies (the upper left
//! one if all are taken).
void placeLockBadge(Graph *g, QWidget *badge)
{
    const QWidget *canvas = badge->parentWidget();
    const int right = canvas->width() - badge->width() - 8;
    const int bottom = canvas->height() - badge->height() - 8;
    QPoint pos(8, 8);
    for (const QPoint &corner :
         { QPoint(8, 8), QPoint(right, 8), QPoint(8, bottom), QPoint(right, bottom) }) {
        const QRect r(corner, badge->size());
        if (!canvas->rect().contains(r))
            continue;
        bool taken = false;
        for (int id : g->textMarkerKeys()) {
            const Legend *note = g->textMarker(id);
            if (note && note->isVisible() && note->rect().intersects(r))
                taken = true;
        }
        if (!taken) {
            pos = corner;
            break;
        }
    }
    if (badge->pos() != pos)
        badge->move(pos);
}

//! Looks at the badge's place again after the canvas was drawn, when the notes have their place.
class LockBadgePlacer : public QObject
{
public:
    LockBadgePlacer(Graph *g, QWidget *badge) : QObject(badge), d_graph(g), d_badge(badge)
    {
        d_timer.setSingleShot(true);
        connect(&d_timer, &QTimer::timeout, this, [this]() {
            if (d_graph && !d_badge->isHidden())
                placeLockBadge(d_graph, d_badge);
        });
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint && !d_timer.isActive())
            d_timer.start(0);
        return QObject::eventFilter(watched, event);
    }

private:
    QPointer<Graph> d_graph;
    QWidget *d_badge;
    QTimer d_timer;
};
} // namespace

void RecalcManager::updateLockBadge(Graph *g)
{
    if (!g || !g->plotWidget() || !g->plotWidget()->canvas())
        return;

    QWidget *canvas = g->plotWidget()->canvas();
    auto *badge = canvas->findChild<QPushButton *>(QStringLiteral("ToriGraphRecalcLockBadge"),
                                                   Qt::FindDirectChildrenOnly);

    const int nActive = activeLinkCount(g);
    bool anyEnabled = false;
    bool anyAuto = false;
    for (const RecalcLink &lnk : d_links) {
        if (!isLinkAlive(lnk) || lnk.graph != g || effectiveMode(lnk) == Disabled)
            continue;
        anyEnabled = true;
        if (effectiveMode(lnk) == Auto)
            anyAuto = true;
    }
    // A graph whose own links were all switched off from the badge keeps a (grey) badge, so
    // that the menu to switch them on again stays reachable (N1-01). The badge is hidden only
    // when the graph has no links or the global switch turned recalculation off.
    if (nActive <= 0 || (!anyEnabled && d_mode == Disabled)) {
        if (badge)
            badge->hide();
        g->setProperty("recalcLockBadgeText", QString());
        g->setProperty("recalcLockState", QStringLiteral("Disabled"));
        return;
    }

    if (!badge) {
        badge = new QPushButton(canvas);
        badge->setObjectName(QStringLiteral("ToriGraphRecalcLockBadge"));
        badge->setFocusPolicy(Qt::NoFocus);
        badge->setCursor(Qt::PointingHandCursor);
        canvas->installEventFilter(new LockBadgePlacer(g, badge));
        QPointer<Graph> safeG(g);
        QObject::connect(badge, &QPushButton::clicked, this, [this, safeG]() {
            if (!safeG)
                return;
            Graph *grp = safeG.data();
            bool anyRunnable = false;
            for (const RecalcLink &lnk : d_links) {
                if (isLinkAlive(lnk) && lnk.graph == grp && effectiveMode(lnk) != Disabled)
                    anyRunnable = true;
            }
            // A click on a pending badge recalculates; switched-off links cannot be run, so the
            // menu (to switch them on) opens instead.
            if (anyRunnable && hasDirtyLinks(grp) && lastError(grp).isEmpty()) {
                recalculateAll(grp);
                return;
            }
            // The checks show the modes chosen for this graph's links (not the global switch).
            bool curAnyEnabled = false;
            bool curAnyAuto = false;
            bool curAllManual = true;
            for (const RecalcLink &lnk : d_links) {
                if (!isLinkAlive(lnk) || lnk.graph != grp || lnk.mode == Disabled)
                    continue;
                curAnyEnabled = true;
                if (lnk.mode == Auto) {
                    curAnyAuto = true;
                    curAllManual = false;
                }
            }
            QPointer<RecalcManager> self(this);
            QPointer<QMenu> menu = new QMenu(grp);
            QAction *actNow = menu->addAction(QObject::tr("Recalculate Layer Now"));
            menu->addSeparator();
            QAction *actAuto = menu->addAction(QObject::tr("Auto Recalculate (Green Lock)"));
            actAuto->setCheckable(true);
            actAuto->setChecked(curAnyAuto);
            QAction *actManual = menu->addAction(QObject::tr("Manual Recalculate"));
            actManual->setCheckable(true);
            actManual->setChecked(!curAnyAuto && curAllManual);
            QAction *actDisable = menu->addAction(QObject::tr("Disable Recalculation"));
            actDisable->setCheckable(true);
            actDisable->setChecked(!curAnyEnabled);
            menu->addSeparator();
            QAction *actClear = menu->addAction(QObject::tr("Remove Recalculation Links on Graph"));

            QAction *picked = menu->exec(QCursor::pos());
            int actionId = 0;
            if (!menu.isNull() && picked) {
                if (picked == actNow)
                    actionId = 1;
                else if (picked == actAuto)
                    actionId = 2;
                else if (picked == actManual)
                    actionId = 3;
                else if (picked == actDisable)
                    actionId = 4;
                else if (picked == actClear)
                    actionId = 5;
            }
            if (menu)
                delete menu.data();
            if (!self || !safeG)
                return;
            if (actionId == 1)
                recalculateAll(safeG.data());
            // Only this graph's links: other graphs and the worksheet links keep their modes.
            else if (actionId == 2)
                setGraphRecalcMode(safeG.data(), Auto);
            else if (actionId == 3)
                setGraphRecalcMode(safeG.data(), Manual);
            else if (actionId == 4)
                setGraphRecalcMode(safeG.data(), Disabled);
            else if (actionId == 5)
                removeLinksForGraph(safeG.data());
        });
    }

    const bool dirty = hasDirtyLinks(g);
    const char *text = nullptr;
    QString style;
    QString state;

    const QString errText = lastError(g);

    if (!anyEnabled) {
        text = QT_TR_NOOP("[Recalc Off]");
        state = QStringLiteral("Disabled");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(120, 120, 120, 210); color: #ffffff; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #505050; "
                "border-radius: 4px; padding: 2px 6px; }");
    } else if (!errText.isEmpty()) {
        text = QT_TR_NOOP("[Recalc Error !]");
        state = QStringLiteral("Error");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(190, 40, 40, 235); color: #ffffff; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #701818; "
                "border-radius: 4px; padding: 2px 6px; }");
    } else if (dirty) {
        text = QT_TR_NOOP("[Recalc Pending !]");
        state = QStringLiteral("Pending");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(230, 175, 25, 235); color: #181818; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #8a6400; "
                "border-radius: 4px; padding: 2px 6px; }");
    } else if (anyAuto) {
        text = QT_TR_NOOP("[Auto \xE2\x9C\x93]");
        state = QStringLiteral("Auto");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(34, 139, 34, 225); color: #ffffff; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #145a14; "
                "border-radius: 4px; padding: 2px 6px; }");
    } else {
        text = QT_TR_NOOP("[Manual \xE2\x9C\x93]");
        state = QStringLiteral("Manual");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(65, 105, 155, 220); color: #ffffff; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #2b4a70; "
                "border-radius: 4px; padding: 2px 6px; }");
    }

    badge->setText(QObject::tr(text));
    badge->setToolTip(errText.isEmpty()
                              ? QObject::tr("Dynamic Recalculation (%1 active link(s))").arg(nActive)
                              : QObject::tr("Dynamic Recalculation (%1 active link(s))\n%2")
                                        .arg(nActive)
                                        .arg(errText));
    badge->setStyleSheet(style);
    badge->adjustSize();
    placeLockBadge(g, badge);
    badge->show();
    badge->raise();

    g->setProperty("recalcLockBadgeText", QString::fromUtf8(text));
    g->setProperty("recalcLockState", state);
}

// ----------------------------------------------------------------------------
// Persistence (.sciprj) and rename tracking
// ----------------------------------------------------------------------------

QString RecalcManager::serializeLinksXml(const QVector<const RecalcLink *> &links,
                                         const Graph *g) const
{
    if (links.isEmpty())
        return QString();

    QString out;
    QXmlStreamWriter w(&out);
    w.setAutoFormatting(false);
    w.writeStartElement(QStringLiteral("RecalcLinks"));
    w.writeAttribute(QStringLiteral("version"), QStringLiteral("1"));
    for (const RecalcLink *lnkPtr : links) {
        if (!lnkPtr || lnkPtr->srcTable.isNull())
            continue;
        const RecalcLink &lnk = *lnkPtr;
        w.writeStartElement(QStringLiteral("Link"));
        w.writeAttribute(QStringLiteral("op"), QString::number(static_cast<int>(lnk.op)));
        w.writeAttribute(QStringLiteral("mode"), QString::number(static_cast<int>(lnk.mode)));
        w.writeAttribute(QStringLiteral("srcTable"), lnk.srcTable->name());
        w.writeAttribute(QStringLiteral("srcCurve"), lnk.srcCurveTitle);
        w.writeAttribute(QStringLiteral("outCurve"), lnk.outCurveTitle);
        w.writeAttribute(QStringLiteral("desiredOut"), lnk.desiredOutTitle);
        w.writeAttribute(QStringLiteral("resultTable"),
                         lnk.resultTable ? lnk.resultTable->name() : QString());
        if (lnk.plotTable)
            w.writeAttribute(QStringLiteral("plotTable"), lnk.plotTable->name());
        if (lnk.weightTable)
            w.writeAttribute(QStringLiteral("weightTable"), lnk.weightTable->name());
        w.writeAttribute(QStringLiteral("dirty"), lnk.dirty ? QStringLiteral("1")
                                                            : QStringLiteral("0"));
        if (!lnk.drawn && !lnk.outCurveTitle.isEmpty())
            w.writeAttribute(QStringLiteral("drawn"), QStringLiteral("0"));
        const int smIdx =
                (g && lnk.summaryMarkerId >= 0)
                        ? const_cast<Graph *>(g)->textMarkerKeys().indexOf(lnk.summaryMarkerId)
                        : -1;
        if (smIdx >= 0)
            w.writeAttribute(QStringLiteral("summaryMarkerIndex"), QString::number(smIdx));
        for (const QString &extra : lnk.extraCurveTitles)
            w.writeTextElement(QStringLiteral("Extra"), extra);
        const QByteArray json = QJsonDocument::fromVariant(QVariant(paramsNow(lnk)))
                                        .toJson(QJsonDocument::Compact);
        w.writeTextElement(QStringLiteral("Params"), QString::fromUtf8(json));
        w.writeEndElement(); // Link
    }
    w.writeEndElement(); // RecalcLinks
    return out;
}

QString RecalcManager::saveLinksXmlForGraph(const Graph *g) const
{
    if (!g)
        return QString();
    QVector<const RecalcLink *> matches;
    for (const RecalcLink &lnk : d_links) {
        if (lnk.graph.data() == g && !lnk.srcTable.isNull())
            matches.append(&lnk);
    }
    return serializeLinksXml(matches, g);
}

QString RecalcManager::saveWorksheetLinksXml() const
{
    QVector<const RecalcLink *> matches;
    for (const RecalcLink &lnk : d_links) {
        if (lnk.graph.isNull() && !lnk.srcTable.isNull() && !lnk.resultTable.isNull())
            matches.append(&lnk);
    }
    const QString xml = serializeLinksXml(matches, nullptr);
    return xml.isEmpty() ? QString()
                         : QStringLiteral("<ToriWorksheetRecalcLinks>\t%1\n").arg(xml);
}

void RecalcManager::restoreLinkXmlForGraph(ApplicationWindow *app, Graph *g, const QString &xml)
{
    if (!g)
        return;
    restoreLinksXmlInternal(app, g, xml);
}

void RecalcManager::copyLinksToGraph(ApplicationWindow *app, Graph *g, const QString &xml,
                                     bool takeResultSheets)
{
    if (!g || xml.isEmpty())
        return;
    {
        // the names in xml are those of this project, not of an appended one
        ApplicationWindowInternal::ScopedDisableRenamedLookup guard;
        restoreLinksXmlInternal(app, g, xml);
    }
    if (takeResultSheets)
        return;
    for (int i = d_links.size() - 1; i >= 0; --i) {
        RecalcLink &link = d_links[i];
        if (link.graph != g)
            continue;
        link.resultTable = nullptr;
        link.plotTable = nullptr;
        const QStringList curves = g->curvesList();
        bool shown = curves.contains(link.outCurveTitle)
                || g->textMarkerKeys().contains(link.summaryMarkerId);
        for (const QString &extra : link.extraCurveTitles)
            shown = shown || curves.contains(extra);
        if (!shown || !curves.contains(link.srcCurveTitle))
            d_links.removeAt(i);
    }
    updateLockBadge(g);
}

void RecalcManager::restoreWorksheetLinksXml(ApplicationWindow *app, const QString &xml,
                                             const QStringList &renamedTables)
{
    const QLatin1String prefix("<ToriWorksheetRecalcLinks>\t");
    const QString payload = xml.startsWith(prefix) ? xml.mid(prefix.size()).trimmed() : xml;
    restoreLinksXmlInternal(app, nullptr, payload, renamedTables);
}

void RecalcManager::restoreLinksXmlInternal(ApplicationWindow *app, Graph *g, const QString &xml,
                                            const QStringList &renamedTables)
{
    // Name of a table in this project: a table renamed on appendProject (pairs of saved name,
    // new name) is looked up by its new name, never by the saved one, which may belong to a
    // table of the project the file was appended to (N1-06).
    auto mappedTableName = [&renamedTables](const QString &saved) -> QString {
        if (saved.isEmpty())
            return saved;
        QString out = saved;
        for (int k = 0; k + 1 < renamedTables.size(); k += 2) {
            if (renamedTables.at(k) == saved)
                out = renamedTables.at(k + 1);
        }
        return out;
    };
    if (d_recalculating)
        return;
    ApplicationWindow *effApp = app ? app : d_app.data();
    if (effApp && d_app.isNull())
        d_app = effApp;
    if (!effApp || xml.trimmed().isEmpty())
        return;

    // Recalc link attributes ("srcTable", "resultTable", "plotTable") store exact Table names,
    // never "Table_Column" specs. ApplicationWindow::table() falls back to longest-prefix matching
    // when a table is absent (e.g. an OLE embed_scope="graph" stream omits "T_FitLive_FitNL1", so
    // table("T_FitLive_FitNL1") would return "T_FitLive"). Resolve by exact table name only,
    // applying the exact rename map once when not already remapped by mappedTableName().
    auto findExactTable = [&renamedTables, effApp](const QString &name) -> Table * {
        if (name.isEmpty())
            return nullptr;
        QString lookupName = name;
        if (renamedTables.isEmpty()
            && ApplicationWindowInternal::renamedLookupSuppressionDepth() == 0
            && !effApp->renamedTables.isEmpty()) {
            for (int k = 0; k + 1 < effApp->renamedTables.size(); k += 2) {
                if (effApp->renamedTables.at(k) == name)
                    lookupName = effApp->renamedTables.at(k + 1);
            }
        }
        Table *cand = nullptr;
        {
            ApplicationWindowInternal::ScopedDisableRenamedLookup guard;
            cand = effApp->table(lookupName);
        }
        return (cand && cand->name() == lookupName) ? cand : nullptr;
    };

    pruneDeadLinks();

    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement() || r.name().toString() != QLatin1String("Link"))
            continue;

        const QXmlStreamAttributes a = r.attributes();
        bool opOk = false;
        const int opInt = a.value(QLatin1String("op")).toString().toInt(&opOk);

        RecalcLink link;
        link.op = static_cast<OpType>(opInt);
        bool modeOk = false;
        const int modeInt = a.value(QLatin1String("mode")).toString().toInt(&modeOk);
        if (modeOk && modeInt >= int(Auto) && modeInt <= int(Disabled))
            link.mode = static_cast<RecalcMode>(modeInt);
        else
            link.mode = d_mode;
        link.srcCurveTitle = a.value(QLatin1String("srcCurve")).toString();
        link.outCurveTitle = a.value(QLatin1String("outCurve")).toString();
        link.desiredOutTitle = a.value(QLatin1String("desiredOut")).toString();
        link.dirty = (a.value(QLatin1String("dirty")).toString() == QLatin1String("1"));
        link.drawn = (a.value(QLatin1String("drawn")).toString() != QLatin1String("0"));
        const QString smIdxStr = a.value(QLatin1String("summaryMarkerIndex")).toString();
        bool smOk = false;
        const int smIdx = smIdxStr.isEmpty() ? -1 : smIdxStr.toInt(&smOk);
        const QVector<int> textKeys = g ? g->textMarkerKeys() : QVector<int>();
        if (g && smOk && smIdx >= 0 && smIdx < textKeys.size())
            link.summaryMarkerId = textKeys.at(smIdx);
        const QString savedSrcTblName = a.value(QLatin1String("srcTable")).toString();
        const QString savedResTblName = a.value(QLatin1String("resultTable")).toString();
        const QString savedPlotTblName = a.value(QLatin1String("plotTable")).toString();
        const QString srcTblName = mappedTableName(savedSrcTblName);
        const QString resTblName = mappedTableName(savedResTblName);
        const QString plotTblName = mappedTableName(savedPlotTblName);
        const QString savedWeightTblName = a.value(QLatin1String("weightTable")).toString();

        while (!r.atEnd()) {
            r.readNext();
            if (r.isEndElement() && r.name().toString() == QLatin1String("Link"))
                break;
            if (!r.isStartElement())
                continue;
            const QString el = r.name().toString();
            if (el == QLatin1String("Extra")) {
                link.extraCurveTitles.append(r.readElementText());
            } else if (el == QLatin1String("Params")) {
                QJsonParseError perr;
                const QJsonDocument doc =
                        QJsonDocument::fromJson(r.readElementText().toUtf8(), &perr);
                if (perr.error == QJsonParseError::NoError && doc.isObject())
                    link.params = doc.toVariant().toMap();
            }
        }

        if (!opOk || opInt < int(OpLinearFit) || opInt > int(OpIntegrate))
            continue;

        Table *src = findExactTable(srcTblName);
        const bool srcFromExactLookup = (src != nullptr);
        if (!src && g) {
            if (auto *dc = dynamic_cast<DataCurve *>(g->curve(link.srcCurveTitle)))
                src = dc->table();
        }
        if (!src)
            continue; // the source table is gone; nothing to link to
        Table *res = findExactTable(resTblName);
        if (res == src)
            res = nullptr; // output sheet must never alias the source data table
        if (!g && !res)
            continue; // graphless link requires its result table

        Table *plotTbl = findExactTable(plotTblName);
        if (plotTbl == src)
            plotTbl = nullptr;

        auto remapPrefixPair = [](QString &title, const QString &oldTbl, const QString &newTbl) {
            if (oldTbl.isEmpty() || newTbl.isEmpty() || oldTbl == newTbl)
                return;
            const QString oldPrefix = oldTbl + QLatin1Char('_');
            if (title.startsWith(oldPrefix)) {
                title = newTbl + QLatin1Char('_') + title.mid(oldPrefix.size());
                const int bracket = title.lastIndexOf(QLatin1String(" [") + oldPrefix);
                if (bracket > 0 && title.endsWith(QLatin1Char(']'))) // see Graph::curveName()
                    title.replace(bracket + 2, oldTbl.size(), newTbl);
            }
        };

        const QString origSrcCurveTitle = link.srcCurveTitle;
        if (srcFromExactLookup && !savedSrcTblName.isEmpty() && src->name() != savedSrcTblName)
            remapPrefixPair(link.srcCurveTitle, savedSrcTblName, src->name());

        struct TblRenameEntry
        {
            QString oldName;
            QString newName;
        };
        QVector<TblRenameEntry> outCandidates;
        if (!savedResTblName.isEmpty())
            outCandidates.append({ savedResTblName, res ? res->name() : savedResTblName });
        if (!savedPlotTblName.isEmpty())
            outCandidates.append({ savedPlotTblName, plotTbl ? plotTbl->name() : savedPlotTblName });
        // The curve may be drawn from a hidden table that is neither of the two (a smoothed or
        // normalised curve): the tables renamed while the project was appended. For a name that
        // was renamed more than once the last pair counts, as in findExactTable().
        const QStringList renamed = !renamedTables.isEmpty() ? renamedTables
                : ApplicationWindowInternal::renamedLookupSuppressionDepth() == 0
                ? effApp->renamedTables
                : QStringList();
        for (int k = renamed.size() / 2 * 2 - 2; k >= 0; k -= 2)
            outCandidates.append({ renamed.at(k), renamed.at(k + 1) });
        std::stable_sort(outCandidates.begin(), outCandidates.end(),
                         [](const TblRenameEntry &lhs, const TblRenameEntry &rhs) {
                             return lhs.oldName.size() > rhs.oldName.size();
                         });

        auto remapBestOutPrefix = [&](QString &title) {
            for (const TblRenameEntry &c : outCandidates) {
                if (title.startsWith(c.oldName + QLatin1Char('_'))) {
                    if (!c.newName.isEmpty() && c.newName != c.oldName)
                        remapPrefixPair(title, c.oldName, c.newName);
                    return;
                }
            }
        };

        remapBestOutPrefix(link.outCurveTitle);
        remapBestOutPrefix(link.desiredOutTitle);
        static const QStringList kBandSuffixes = { QStringLiteral("_PredUpper"),
                                                   QStringLiteral("_PredLower"),
                                                   QStringLiteral("_ConfUpper"),
                                                   QStringLiteral("_ConfLower") };
        for (QString &extra : link.extraCurveTitles) {
            bool isSrcBand = false;
            if (!origSrcCurveTitle.isEmpty()) {
                for (const QString &sfx : kBandSuffixes) {
                    if (extra == origSrcCurveTitle + sfx) {
                        isSrcBand = true;
                        break;
                    }
                }
            }
            if (isSrcBand) {
                if (srcFromExactLookup && !savedSrcTblName.isEmpty()
                    && src->name() != savedSrcTblName) {
                    remapPrefixPair(extra, savedSrcTblName, src->name());
                }
            } else {
                remapBestOutPrefix(extra);
            }
        }

        link.app = effApp;
        link.graph = g;
        link.srcTable = src;
        link.rows = inputRows(link);
        link.resultTable = res;
        link.plotTable = plotTbl;
        link.weightTable = findExactTable(mappedTableName(savedWeightTblName));
        if (link.weightTable) {
            QString column = weightColumn(link.params);
            remapPrefixPair(column, savedWeightTblName, link.weightTable->name());
            setWeightColumn(link.params, column);
            connectLinkSources(nullptr, link.weightTable);
        }

        int found = -1;
        for (int i = 0; i < d_links.size(); ++i) {
            const RecalcLink &ex = d_links[i];
            const bool sameOut =
                    (link.outCurveTitle.isEmpty() && link.desiredOutTitle.isEmpty())
                    || (!link.outCurveTitle.isEmpty() && ex.outCurveTitle == link.outCurveTitle)
                    || (!link.desiredOutTitle.isEmpty()
                        && (ex.desiredOutTitle == link.desiredOutTitle
                            || ex.outCurveTitle == link.desiredOutTitle));
            if (ex.graph.data() == g && ex.op == link.op && ex.srcTable.data() == src
                && ex.resultTable.data() == res && ex.plotTable == link.plotTable
                && ex.srcCurveTitle == link.srcCurveTitle && sameOut) {
                found = i;
                break;
            }
        }
        if (found >= 0) {
            link.id = d_links[found].id;
            d_links[found] = link;
        } else {
            link.id = d_next_id++;
            const int restoredId = link.id;
            d_links.append(link);
            if (g) {
                connect(g, &QObject::destroyed, this, [this, restoredId]() {
                    const int idx = findLinkIndexById(restoredId);
                    if (idx >= 0)
                        d_links.removeAt(idx);
                });
            } else if (res) {
                connect(res, &QObject::destroyed, this, [this, restoredId]() {
                    const int idx = findLinkIndexById(restoredId);
                    if (idx >= 0)
                        d_links.removeAt(idx);
                });
            }
        }
        connectLinkSources(g, src, res);
    }

    if (g)
        updateLockBadge(g);
}

void RecalcManager::notifyTableRenamed(const QString &oldName, const QString &newName)
{
    if (oldName.isEmpty() || newName.isEmpty() || oldName == newName)
        return;

    const QString oldPrefix = oldName + QLatin1Char('_');
    const QString newPrefix = newName + QLatin1Char('_');
    const QStringList owners{ oldName, newName };
    const std::function<QString(const QString &)> mapper = [&](const QString &t) -> QString {
        return t.startsWith(oldPrefix) ? newPrefix + t.mid(oldPrefix.size()) : QString();
    };

    for (RecalcLink &lnk : d_links) {
        Graph *g = lnk.graph.data();
        rewriteTitleRef(g, lnk.srcCurveTitle, mapper, owners, lnk.srcTable.data());

        const QString prevOut = lnk.outCurveTitle;
        if (rewriteTitleRef(g, lnk.outCurveTitle, mapper, owners, nullptr)
            && lnk.desiredOutTitle == prevOut)
            lnk.desiredOutTitle = lnk.outCurveTitle;
        for (QString &extra : lnk.extraCurveTitles)
            rewriteTitleRef(g, extra, mapper, owners, nullptr);
        const QString weights = weightColumn(lnk.params);
        if (lnk.weightTable && owners.contains(lnk.weightTable->name())
            && weights.startsWith(oldPrefix))
            setWeightColumn(lnk.params, newPrefix + weights.mid(oldPrefix.size()));
        // srcTable / resultTable are tracked by pointer and need no update; dirty is untouched.
    }
}

void RecalcManager::notifyColumnRenamed(const QString &tblName, const QString &oldCol,
                                        const QString &newCol)
{
    if (tblName.isEmpty() || oldCol.isEmpty() || newCol.isEmpty() || oldCol == newCol)
        return;

    const QString tblPrefix = tblName + QLatin1Char('_');
    auto full = [&](const QString &col) {
        return col.startsWith(tblPrefix) ? col : tblPrefix + col;
    };
    const QString oldTitle = full(oldCol);
    const QString newTitle = full(newCol);
    if (oldTitle == newTitle)
        return;
    const QStringList owners{ tblName };
    const std::function<QString(const QString &)> mapper = [&](const QString &t) -> QString {
        return t == oldTitle ? newTitle : QString();
    };

    for (RecalcLink &lnk : d_links) {
        Graph *g = lnk.graph.data();
        rewriteTitleRef(g, lnk.srcCurveTitle, mapper, owners, lnk.srcTable.data());

        const QString prevOut = lnk.outCurveTitle;
        if (rewriteTitleRef(g, lnk.outCurveTitle, mapper, owners, nullptr)
            && lnk.desiredOutTitle == prevOut)
            lnk.desiredOutTitle = lnk.outCurveTitle;
        for (QString &extra : lnk.extraCurveTitles)
            rewriteTitleRef(g, extra, mapper, owners, nullptr);
        if (lnk.weightTable && lnk.weightTable->name() == tblName
            && weightColumn(lnk.params) == oldTitle)
            setWeightColumn(lnk.params, newTitle);
    }

    // Worksheet links name their input columns by short name in the parameters; follow the
    // rename so that the recalculation reads the same column (N1-08).
    const QString oldShort = oldCol.startsWith(tblPrefix) ? oldCol.mid(tblPrefix.size()) : oldCol;
    const QString newShort = newCol.startsWith(tblPrefix) ? newCol.mid(tblPrefix.size()) : newCol;
    for (RecalcLink &lnk : d_links) {
        if (!lnk.graph.isNull() || !lnk.srcTable || lnk.srcTable->name() != tblName)
            continue;
        bool changed = false;
        for (const QString &key : { QStringLiteral("xCol"), QStringLiteral("yCol") }) {
            if (lnk.params.value(key).toString() == oldShort) {
                lnk.params.insert(key, newShort);
                changed = true;
            }
        }
        if (changed)
            lnk.srcCurveTitle = QStringLiteral("%1:%2")
                                        .arg(lnk.params.value(QStringLiteral("xCol")).toString(),
                                             lnk.params.value(QStringLiteral("yCol")).toString())
                                        .remove(rowIndexColumn());
    }
}

void RecalcManager::repeatForAllCurves(ApplicationWindow *app, Graph *g, OpType op,
                                       const QVariantMap &params)
{
    RecalcManager *mgr = instance(app);
    ApplicationWindow *effApp = app ? app : mgr->d_app.data();
    if (!effApp || !g)
        return;

    const QList<QwtPlotCurve *> existingFits = g->fitCurvesList();
    QStringList existingOuts;
    for (const RecalcLink &lnk : mgr->d_links) {
        if (lnk.graph == g && !lnk.outCurveTitle.isEmpty())
            existingOuts.append(lnk.outCurveTitle);
    }

    const QStringList candidates = g->analysableCurvesList();
    QStringList sourceCurves;
    for (const QString &ct : candidates) {
        QwtPlotCurve *cv = g->curve(ct);
        if (!cv || existingFits.contains(cv) || existingOuts.contains(ct))
            continue;
        if (dynamic_cast<FunctionCurve *>(cv) != nullptr)
            continue;
        sourceCurves.append(ct);
    }

    // all the curves are one step for Undo
    const ScopedProjectUndoStep oneStep(effApp->project());
    const ScopedMultiLayerUndoStep oneGraphStep(g->multiLayerParent(), tr("Repeat for All Curves"));

    static const QColor kBatchColors[] = { QColor(215, 35, 35),  QColor(25, 95, 195),
                                           QColor(25, 145, 70),  QColor(155, 55, 185),
                                           QColor(225, 125, 15), QColor(20, 155, 170) };

    for (int idx = 0; idx < sourceCurves.size(); ++idx) {
        QVariantMap linkParams = params;
        const QString &srcTitle = sourceCurves[idx];
        auto *srcDc = dynamic_cast<DataCurve *>(g->curve(srcTitle));
        Table *srcTbl = srcDc ? srcDc->table() : nullptr;

        const QStringList before = g->curvesList();
        const QColor outColor = kBatchColors[idx % 6];

        Table *opResultTbl = nullptr;
        switch (op) {
        case OpLinearFit: {
            LinearFit fitter(effApp, g, srcTitle);
            if (!fitter.error()) {
                fitter.setColor(outColor);
                fitter.generateFunction(true,
                                        effApp->d_2_linear_fit_points
                                                ? 2
                                                : std::max(2, effApp->fitPoints));
                linkParams.insert(QStringLiteral("fit"), fitter.settings(false));
                fitter.fit();
            }
            break;
        }
        case OpPolyFit: {
            int order = std::max(1, params.value(QStringLiteral("order"), 2).toInt());
            QString cTitle = srcTitle;
            PolynomialFit fitter(effApp, g, cTitle, order, false);
            if (!fitter.error()) {
                fitter.setColor(outColor);
                fitter.generateFunction(true, std::max(2, effApp->fitPoints));
                linkParams.insert(QStringLiteral("fit"), fitter.settings(false));
                fitter.fit();
            }
            break;
        }
        case OpNonLinearBuiltIn: {
            NonLinearFit fitter(effApp, g, srcTitle);
            if (!fitter.error()) {
                fitter.setColor(outColor);
                const QString modelName =
                        params.value(QStringLiteral("model"), QStringLiteral("GaussAmp")).toString();
                if (!fitter.setBuiltInModel(modelName)) {
                    const QString formula = params.value(QStringLiteral("formula")).toString();
                    const QStringList pList = params.value(QStringLiteral("paramNames")).toStringList();
                    if (!formula.isEmpty() && !pList.isEmpty()) {
                        fitter.setParametersList(pList);
                        fitter.setFormula(formula);
                    } else {
                        fitter.setBuiltInModel(QStringLiteral("GaussAmp"));
                    }
                }
                fitter.guessInitialValues();
                fitter.generateFunction(true, std::max(20, effApp->fitPoints));
                linkParams.insert(QStringLiteral("fit"), fitter.settings(false));
                fitter.fit();
            }
            break;
        }
        case OpMultiPeakFit: {
            int profile = params.value(QStringLiteral("profile"), int(MultiPeakFit::Gauss)).toInt();
            int peaks = std::max(1, params.value(QStringLiteral("peaks"), 2).toInt());
            MultiPeakFit fitter(effApp, g, static_cast<MultiPeakFit::PeakProfile>(profile), peaks);
            fitter.enablePeakCurves(false);
            if (fitter.setDataFromCurve(srcTitle)) {
                fitter.setColor(outColor);
                fitter.autoDetectPeaks(peaks, 0.08);
                fitter.generateFunction(true, 200);
                linkParams.insert(QStringLiteral("fit"), fitter.settings(false));
                fitter.fit();
            }
            break;
        }
        case OpSmooth: {
            int method =
                    params.value(QStringLiteral("method"), int(SmoothFilter::SavitzkyGolay)).toInt();
            SmoothFilter sf(effApp, g, srcTitle, method);
            sf.setSilent(true);
            if (!sf.error()) {
                sf.setColor(outColor);
                int pts = std::max(3, params.value(QStringLiteral("points"), 5).toInt());
                if (method == int(SmoothFilter::SavitzkyGolay)) {
                    int rightPts = params.contains(QStringLiteral("rightPoints"))
                            ? std::max(0, params.value(QStringLiteral("rightPoints")).toInt())
                            : std::max(1, pts / 2);
                    int leftPts = params.contains(QStringLiteral("leftPoints"))
                            ? std::max(0, params.value(QStringLiteral("leftPoints")).toInt())
                            : rightPts;
                    sf.setPolynomOrder(0);
                    sf.setSmoothPoints(rightPts, leftPts);
                    sf.setPolynomOrder(std::clamp(
                            params.value(QStringLiteral("polyOrder"), 2).toInt(), 0,
                            leftPts + rightPts));
                } else {
                    sf.setSmoothPoints(pts, 0);
                }
                sf.run();
            }
            break;
        }
        case OpNormalize: {
            if (QwtPlotCurve *nc = createNormalizedCurveOnGraph(effApp, g, srcTitle, params))
                nc->setPen(QPen(outColor, 2));
            break;
        }
        case OpDifferentiate: {
            Differentiation diff(effApp, g, srcTitle);
            if (!diff.error()) {
                diff.setColor(outColor);
                diff.run();
            }
            break;
        }
        case OpRobustFit: {
            int method = params.value(QStringLiteral("method"),
                                      int(PiecewiseAndRobustFit::TukeyBisquare))
                                 .toInt();
            double tau = params.value(QStringLiteral("quantileTau"), 0.5).toDouble();
            auto res = PiecewiseAndRobustFit::fitRobustOrQuantileLinear(
                    effApp, g, srcTitle,
                    static_cast<PiecewiseAndRobustFit::RobustMethod>(method), tau, false);
            if (res.converged && res.fittedCurve) {
                res.fittedCurve->setPen(QPen(outColor, 2));
                opResultTbl = res.reportTable;
            } else {
                if (res.fittedCurve) {
                    Table *hidTbl = nullptr;
                    if (auto *dc = dynamic_cast<DataCurve *>(res.fittedCurve))
                        hidTbl = dc->table();
                    for (int ci = 0; ci < g->curves(); ++ci) {
                        if (g->curve(ci) == res.fittedCurve) {
                            g->removeCurve(ci);
                            break;
                        }
                    }
                    if (hidTbl && effApp && !hidTbl->isVisible()) {
                        bool stillUsed = false;
                        for (MyWidget *w : effApp->windowsList()) {
                            auto *mlw = qobject_cast<MultiLayer *>(w);
                            if (!mlw)
                                continue;
                            for (Graph *lg : mlw->layersList()) {
                                if (!lg)
                                    continue;
                                for (int ci = 0; ci < lg->curves(); ++ci) {
                                    if (auto *dc2 = dynamic_cast<DataCurve *>(lg->curve(ci))) {
                                        if (dc2->table() == hidTbl) {
                                            stillUsed = true;
                                            break;
                                        }
                                    }
                                }
                                if (stillUsed)
                                    break;
                            }
                            if (stillUsed)
                                break;
                        }
                        if (!stillUsed) {
                            hidTbl->askOnCloseEvent(false);
                            effApp->closeWindow(hidTbl);
                        }
                    }
                }
                if (res.reportTable) {
                    res.reportTable->askOnCloseEvent(false);
                    effApp->closeWindow(res.reportTable);
                }
            }
            break;
        }
        case OpPiecewiseFit: {
            int segments = std::clamp(
                    params.value(QStringLiteral("segments"),
                                 params.value(QStringLiteral("numSegments"), 2))
                            .toInt(),
                    2, 3);
            auto res = PiecewiseAndRobustFit::fitPiecewiseLinear(effApp, g, srcTitle, segments,
                                                                 false);
            if (res.converged && res.fittedCurve) {
                res.fittedCurve->setPen(QPen(outColor, 2));
                opResultTbl = res.reportTable;
            } else {
                if (res.fittedCurve) {
                    Table *hidTbl = nullptr;
                    if (auto *dc = dynamic_cast<DataCurve *>(res.fittedCurve))
                        hidTbl = dc->table();
                    for (int ci = 0; ci < g->curves(); ++ci) {
                        if (g->curve(ci) == res.fittedCurve) {
                            g->removeCurve(ci);
                            break;
                        }
                    }
                    if (hidTbl && effApp && !hidTbl->isVisible()) {
                        bool stillUsed = false;
                        for (MyWidget *w : effApp->windowsList()) {
                            auto *mlw = qobject_cast<MultiLayer *>(w);
                            if (!mlw)
                                continue;
                            for (Graph *lg : mlw->layersList()) {
                                if (!lg)
                                    continue;
                                for (int ci = 0; ci < lg->curves(); ++ci) {
                                    if (auto *dc2 = dynamic_cast<DataCurve *>(lg->curve(ci))) {
                                        if (dc2->table() == hidTbl) {
                                            stillUsed = true;
                                            break;
                                        }
                                    }
                                }
                                if (stillUsed)
                                    break;
                            }
                            if (stillUsed)
                                break;
                        }
                        if (!stillUsed) {
                            hidTbl->askOnCloseEvent(false);
                            effApp->closeWindow(hidTbl);
                        }
                    }
                }
                if (res.reportTable) {
                    res.reportTable->askOnCloseEvent(false);
                    effApp->closeWindow(res.reportTable);
                }
            }
            break;
        }
        case OpIIRFilter: {
            int design = params.value(QStringLiteral("design"),
                                      int(AdvancedSignalProc::Butterworth))
                                 .toInt();
            int pass = params.value(QStringLiteral("pass"), int(AdvancedSignalProc::LowPass))
                               .toInt();
            int order = std::clamp(params.value(QStringLiteral("order"), 4).toInt(), 1, 12);
            double fLow = params.value(QStringLiteral("cutoffLowHz"), 10.0).toDouble();
            double fHigh = params.value(QStringLiteral("cutoffHighHz"), 25.0).toDouble();
            bool zeroPhase = params.value(QStringLiteral("zeroPhase"), true).toBool();
            double rippleDb = params.value(QStringLiteral("rippleDb"), 1.0).toDouble();
            if (QwtPlotCurve *fc = AdvancedSignalProc::iirFilter(
                        effApp, g, srcTitle, static_cast<AdvancedSignalProc::IirDesign>(design),
                        static_cast<AdvancedSignalProc::PassType>(pass), order, fLow, fHigh,
                        zeroPhase, rippleDb)) {
                fc->setPen(QPen(outColor, 2));
            }
            break;
        }
        case OpSavGolDeriv: {
            int derivOrder = std::clamp(params.value(QStringLiteral("derivOrder"), 1).toInt(), 1, 4);
            int windowPoints = std::max(3, params.value(QStringLiteral("windowPoints"), 9).toInt());
            int polyOrder = std::max(1, params.value(QStringLiteral("polyOrder"), 3).toInt());
            if (QwtPlotCurve *sc = AdvancedSignalProc::savitzkyGolayDerivative(
                        effApp, g, srcTitle, derivOrder, windowPoints, polyOrder)) {
                sc->setPen(QPen(outColor, 2));
            }
            break;
        }
        case OpWaveletDenoise: {
            int wtype = params.value(QStringLiteral("wavelet"),
                                     int(AdvancedSignalProc::Daubechies4))
                                .toInt();
            int levels = std::clamp(params.value(QStringLiteral("levels"), 4).toInt(), 1, 10);
            bool soft = params.value(QStringLiteral("softThreshold"), true).toBool();
            double scale = params.value(QStringLiteral("thresholdScale"), 1.0).toDouble();
            if (QwtPlotCurve *wc = AdvancedSignalProc::waveletDenoiseDWT(
                        effApp, g, srcTitle,
                        static_cast<AdvancedSignalProc::WaveletType>(wtype), levels, soft, scale)) {
                wc->setPen(QPen(outColor, 2));
            }
            break;
        }
        case OpInterpolate: {
            int method = std::clamp(params.value(QStringLiteral("method"), 0).toInt(), 0, 2);
            int pts = std::max(3, params.value(QStringLiteral("points"), 1000).toInt());
            Interpolation interp(effApp, g, srcTitle, method);
            interp.setSilent(true);
            if (!interp.error()) {
                interp.setColor(outColor);
                interp.setOutputPoints(pts);
                interp.run();
            }
            break;
        }
        case OpIntegrate: {
            int method = std::clamp(params.value(QStringLiteral("method"), 0).toInt(), 0, 2);
            bool plotRes = params.value(QStringLiteral("plotResult"), true).toBool();
            Integration integ(effApp, g, srcTitle);
            integ.setSilent(true);
            if (!integ.error()) {
                integ.setColor(outColor);
                integ.setMethod(static_cast<Integration::InterpolationMethod>(method));
                integ.setPlotResult(plotRes);
                integ.run();
            }
            break;
        }
        }

        const QStringList after = g->curvesList();
        QString newOut;
        for (const QString &cn : after) {
            if (!before.contains(cn)) {
                newOut = cn;
                break;
            }
        }
        if (!newOut.isEmpty() && srcTbl && mgr->recalcMode() != Disabled)
            mgr->registerLink(effApp, g, srcTbl, srcTitle, newOut, op, linkParams, opResultTbl);
    }

    g->replot();
}

// ============================================================================
// DialogThemeManager Implementation
// ============================================================================

void DialogThemeManager::saveTheme(const QString &toolId, const QString &themeName,
                                   const QVariantMap &settings)
{
    const QString tid = toolId.trimmed().isEmpty() ? QStringLiteral("General") : toolId.trimmed();
    const QString tname = themeName.trimmed();
    if (tname.isEmpty())
        return;

    themeMemoryCache()[tid][tname] = settings;

    QByteArray encodedData;
    QDataStream ds(&encodedData, QIODevice::WriteOnly);
    ds.setVersion(QDataStream::Qt_5_12);
    ds << settings;

    const QString encTool = QString::fromLatin1(QUrl::toPercentEncoding(tid));
    const QString encName = QString::fromLatin1(QUrl::toPercentEncoding(tname));

    QSettings &qs = ApplicationWindow::getSettings();
    qs.beginGroup(QStringLiteral("OriginProDialogThemes"));
    qs.beginGroup(encTool);
    qs.setValue(encName, encodedData);
    qs.endGroup();
    qs.endGroup();
    qs.sync();
}

QVariantMap DialogThemeManager::loadTheme(const QString &toolId, const QString &themeName)
{
    const QString tid = toolId.trimmed().isEmpty() ? QStringLiteral("General") : toolId.trimmed();
    const QString tname = themeName.trimmed();
    const auto &cache = themeMemoryCache();
    auto itTool = cache.constFind(tid);
    if (itTool == cache.constEnd())
        return QVariantMap();
    return itTool->value(tname);
}

QStringList DialogThemeManager::themeNames(const QString &toolId)
{
    const auto &cache = themeMemoryCache();
    QStringList names;
    if (toolId.trimmed().isEmpty()) {
        for (auto it = cache.cbegin(); it != cache.cend(); ++it) {
            for (auto kt = it.value().cbegin(); kt != it.value().cend(); ++kt)
                names.append(it.key() + QStringLiteral("/") + kt.key());
        }
    } else {
        auto it = cache.constFind(toolId.trimmed());
        if (it != cache.constEnd())
            names = it.value().keys();
    }
    names.sort();
    return names;
}

void DialogThemeManager::deleteTheme(const QString &toolId, const QString &themeName)
{
    const QString tid = toolId.trimmed().isEmpty() ? QStringLiteral("General") : toolId.trimmed();
    const QString tname = themeName.trimmed();
    if (tname.isEmpty())
        return;

    auto &cache = themeMemoryCache();
    if (cache.contains(tid)) {
        cache[tid].remove(tname);
        if (cache[tid].isEmpty())
            cache.remove(tid);
    }

    const QString encTool = QString::fromLatin1(QUrl::toPercentEncoding(tid));
    const QString encName = QString::fromLatin1(QUrl::toPercentEncoding(tname));

    QSettings &qs = ApplicationWindow::getSettings();
    qs.beginGroup(QStringLiteral("OriginProDialogThemes"));
    qs.beginGroup(encTool);
    qs.remove(encName);
    qs.endGroup();
    qs.endGroup();
    qs.sync();
}

void DialogThemeManager::showManageThemesDialog(QWidget *parent, const QString &toolId)
{
    const QString toolIdCopy = toolId;
    SafeWidgetGuard<QDialog> dlgGuard{ QPointer<QDialog>(new QDialog(parent)) };
    if (!dlgGuard.ptr)
        return;
    QDialog *dlg = dlgGuard.ptr;
    dlg->setWindowTitle(QObject::tr("Manage Analysis Dialog Themes"));
    dlg->setMinimumSize(500, 380);
    QVBoxLayout *mainLay = new QVBoxLayout(dlg);

    QHBoxLayout *topLay = new QHBoxLayout();
    topLay->addWidget(new QLabel(QObject::tr("Filter by Tool:"), dlg));
    QPointer<QComboBox> toolCombo(new QComboBox(dlg));
    toolCombo->addItem(QObject::tr("(All Tools)"), QString());

    auto populateToolCombo = [toolCombo, toolIdCopy]() {
        if (!toolCombo)
            return;
        QString curData = toolCombo->currentData().toString();
        QSignalBlocker blocker(toolCombo.data());
        toolCombo->clear();
        toolCombo->addItem(QObject::tr("(All Tools)"), QString());
        const auto &cache = themeMemoryCache();
        QStringList tids = cache.keys();
        if (!toolIdCopy.isEmpty() && !tids.contains(toolIdCopy))
            tids.append(toolIdCopy);
        tids.sort();
        for (const QString &t : tids) {
            toolCombo->addItem(t, t);
            if ((!curData.isEmpty() && t == curData) || (curData.isEmpty() && t == toolIdCopy))
                toolCombo->setCurrentIndex(toolCombo->count() - 1);
        }
    };
    populateToolCombo();
    topLay->addWidget(toolCombo.data(), 1);
    mainLay->addLayout(topLay);

    QPointer<QListWidget> themeList(new QListWidget(dlg));
    mainLay->addWidget(themeList.data(), 1);

    QPointer<QPlainTextEdit> previewBox(new QPlainTextEdit(dlg));
    previewBox->setReadOnly(true);
    previewBox->setMaximumHeight(110);
    previewBox->setPlaceholderText(QObject::tr("Select a saved theme to inspect its parameters..."));
    mainLay->addWidget(previewBox.data());

    auto refreshThemeList = [themeList, previewBox, toolCombo]() {
        if (!themeList || !previewBox || !toolCombo)
            return;
        themeList->clear();
        previewBox->clear();
        QString filterTid = toolCombo->currentData().toString();
        const auto &cache = themeMemoryCache();
        for (auto it = cache.cbegin(); it != cache.cend(); ++it) {
            if (!filterTid.isEmpty() && it.key() != filterTid)
                continue;
            for (auto kt = it.value().cbegin(); kt != it.value().cend(); ++kt) {
                auto *item = new QListWidgetItem(
                        QStringLiteral("[%1] %2").arg(it.key(), kt.key()), themeList.data());
                item->setData(Qt::UserRole, it.key());
                item->setData(Qt::UserRole + 1, kt.key());
            }
        }
    };
    refreshThemeList();

    QObject::connect(toolCombo.data(), QOverload<int>::of(&QComboBox::currentIndexChanged), dlg,
                     [refreshThemeList](int) { refreshThemeList(); });

    QObject::connect(themeList.data(), &QListWidget::currentItemChanged, dlg,
                     [previewBox](QListWidgetItem *cur, QListWidgetItem *) {
                         if (!previewBox)
                             return;
                         previewBox->clear();
                         if (!cur)
                             return;
                         QString tid = cur->data(Qt::UserRole).toString();
                         QString tname = cur->data(Qt::UserRole + 1).toString();
                         QVariantMap map = loadTheme(tid, tname);
                         QStringList lines;
                         for (auto it = map.cbegin(); it != map.cend(); ++it)
                             lines << QStringLiteral("%1 = %2").arg(it.key(), it.value().toString());
                         previewBox->setPlainText(lines.join(QStringLiteral("\n")));
                     });

    QHBoxLayout *actLay = new QHBoxLayout();
    QPushButton *dupBtn = new QPushButton(QObject::tr("Duplicate / Rename..."), dlg);
    QPushButton *delBtn = new QPushButton(QObject::tr("Delete Selected"), dlg);
    actLay->addWidget(dupBtn);
    actLay->addWidget(delBtn);
    actLay->addStretch();
    mainLay->addLayout(actLay);

    QPointer<QDialog> dlgPtr(dlg);
    QObject::connect(dupBtn, &QPushButton::clicked, dlg,
                     [dlgPtr, themeList, populateToolCombo, refreshThemeList]() {
                         if (!dlgPtr || !themeList)
                             return;
                         QListWidgetItem *cur = themeList->currentItem();
                         if (!cur)
                             return;
                         const QString tid = cur->data(Qt::UserRole).toString();
                         const QString oldName = cur->data(Qt::UserRole + 1).toString();
                         bool ok = false;
                         const QString newName = SafeModal::getText(
                                 dlgPtr.data(), QObject::tr("Duplicate Theme"),
                                 QObject::tr("New theme name:"), QLineEdit::Normal,
                                 oldName + QStringLiteral("_Copy"), &ok);
                         if (!dlgPtr || !ok || newName.trimmed().isEmpty())
                             return;
                         saveTheme(tid, newName.trimmed(), loadTheme(tid, oldName));
                         populateToolCombo();
                         refreshThemeList();
                     });

    QObject::connect(delBtn, &QPushButton::clicked, dlg,
                     [themeList, populateToolCombo, refreshThemeList]() {
                         if (!themeList)
                             return;
                         QListWidgetItem *cur = themeList->currentItem();
                         if (!cur)
                             return;
                         const QString tid = cur->data(Qt::UserRole).toString();
                         const QString tname = cur->data(Qt::UserRole + 1).toString();
                         deleteTheme(tid, tname);
                         populateToolCombo();
                         refreshThemeList();
                     });

    QDialogButtonBox *btns = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    QObject::connect(btns, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    mainLay->addWidget(btns);

    dlg->exec();
}

// ============================================================================
// A-39 Static Stale Marker & A-10 / A-11 / B-103 / C-59 Helpers
// ============================================================================

void RecalcManager::markStaticResultTable(Table *srcTable, Table *outTable, const QString &opLabel)
{
    if (!srcTable || !outTable)
        return;
    outTable->setProperty("torigraph_recalc_type", QStringLiteral("Static"));
    outTable->setProperty("torigraph_recalc_stale", false);
    outTable->setProperty("torigraph_recalc_op", opLabel);
    QPointer<Table> safeOut(outTable);
    QObject::connect(srcTable, &Table::modifiedData, outTable,
                     [safeOut, opLabel](Table *, const QString &) {
                         if (!safeOut)
                             return;
                         safeOut->setProperty("torigraph_recalc_stale", true);
                         const QString baseTitle = safeOut->windowLabel().isEmpty()
                                 ? safeOut->name()
                                 : safeOut->windowLabel();
                         if (!hasStaleMarker(baseTitle)) {
                             const QString suffix = opLabel.isEmpty()
                                     ? QStringLiteral("[Stale]")
                                     : QObject::tr("[Stale - %1]").arg(opLabel);
                             safeOut->setWindowLabel(QStringLiteral("%1 %2").arg(baseTitle, suffix));
                         }
                     },
                     Qt::UniqueConnection);
}

QString RecalcManager::formatNaturalRangeBound(double value, double spanHint, int sigDigits)
{
    if (!std::isfinite(value))
        return QStringLiteral("0");
    const double effSpan = (std::isfinite(spanHint) && spanHint > 0.0) ? spanHint : std::abs(value);
    if (effSpan > 0.0 && std::abs(value) <= 1e-12 * effSpan)
        return QStringLiteral("0");

    const int prec = qBound(3, sigDigits, 9);
    QLocale loc = QLocale::c();
    loc.setNumberOptions(QLocale::OmitGroupSeparator);
    QString s = loc.toString(value, 'g', prec);
    if (s == QLatin1String("-0"))
        s = QStringLiteral("0");
    return s;
}

bool RecalcManager::parseRangeScalar(const QString &text, double *outVal)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return false;

    const QLocale curLoc = QLocale();
    QLocale locNoGroup = curLoc;
    locNoGroup.setNumberOptions((curLoc.numberOptions() & ~QLocale::OmitGroupSeparator)
                                | QLocale::RejectGroupSeparator);
    bool ok = false;
    double val = locNoGroup.toDouble(trimmed, &ok);
    if (ok && std::isfinite(val)) {
        if (outVal)
            *outVal = val;
        return true;
    }

    QLocale cLoc = QLocale::c();
    cLoc.setNumberOptions(QLocale::RejectGroupSeparator);
    val = cLoc.toDouble(trimmed, &ok);
    if (ok && std::isfinite(val)) {
        if (outVal)
            *outVal = val;
        return true;
    }

    try {
        MyParser parser;
        QString expr = trimmed;
        if (curLoc.decimalPoint() == QLatin1Char(','))
            expr.replace(QLatin1Char(','), QLatin1Char('.'));
        parser.SetExpr(expr);
        int nRes = 0;
        const double *vals = parser.Eval(nRes);
        if (nRes == 1 && vals && std::isfinite(vals[0])) {
            if (outVal)
                *outVal = vals[0];
            return true;
        }
    } catch (...) {
    }
    return false;
}

Table *RecalcManager::sourceTableForCurve(Graph *g, const QString &curveTitle)
{
    if (!g || curveTitle.isEmpty())
        return nullptr;
    if (auto *dc = dynamic_cast<DataCurve *>(g->curve(curveTitle)))
        return dc->table();
    return nullptr;
}

bool RecalcManager::readTableXYData(Table *t, const QString &xColName, const QString &yColName,
                                    int startRow, int endRow, double xFrom, double xTo,
                                    bool sortByX, std::vector<double> &outX,
                                    std::vector<double> &outY, std::vector<size_t> &outIndices,
                                    Column **outXCol, Column **outYCol)
{
    outX.clear();
    outY.clear();
    outIndices.clear();
    if (outXCol)
        *outXCol = nullptr;
    if (outYCol)
        *outYCol = nullptr;
    if (!t || t->numRows() <= 0)
        return false;

    const int yi = t->colIndex(yColName);
    Column *yCol = (yi >= 0) ? t->column(yi) : t->column(yColName);
    if (!yCol)
        return false;

    Column *xCol = nullptr;
    if (!xColName.isEmpty()) {
        const int xi = t->colIndex(xColName);
        xCol = (xi >= 0) ? t->column(xi) : t->column(xColName);
    }
    if (!xCol && xColName != rowIndexColumn()) {
        const int yIdx = (yi >= 0) ? yi : t->colIndex(yCol->name());
        const int autoXi = (yIdx >= 0) ? t->colX(yIdx) : -1;
        if (autoXi >= 0)
            xCol = t->column(autoXi);
    }
    if (outXCol)
        *outXCol = xCol;
    if (outYCol)
        *outYCol = yCol;

    const int r0 = qMax(0, startRow);
    const int r1 = (endRow < 0) ? (t->numRows() - 1) : qMin(endRow, t->numRows() - 1);
    if (xFrom > xTo)
        std::swap(xFrom, xTo);

    auto readColScalar = [](Column *col, int row, double &out) -> bool {
        if (!col || row < 0 || row >= col->rowCount() || col->isInvalid(row) || col->isMasked(row))
            return false;
        switch (col->columnMode()) {
        case SciDAVis::ColumnMode::Numeric:
            out = col->valueAt(row);
            return std::isfinite(out);
        case SciDAVis::ColumnMode::DateTime: {
            const QDateTime dt = col->dateTimeAt(row);
            if (!dt.isValid())
                return false;
            out = NumericDateTimeBaseFilter::axisValue(dt);
            return std::isfinite(out);
        }
        case SciDAVis::ColumnMode::Month:
            out = double(col->dateAt(row).month());
            return std::isfinite(out);
        case SciDAVis::ColumnMode::Day:
            out = double(col->dateAt(row).dayOfWeek());
            return std::isfinite(out);
        default: {
            double v = 0.0;
            if (Table::numberInText(col->textAt(row), v) && std::isfinite(v)) {
                out = v;
                return true;
            }
            return false;
        }
        }
    };

    std::vector<std::tuple<double, double, size_t>> pts;
    pts.reserve(size_t(qMax(0, r1 - r0 + 1)));
    for (int r = r0; r <= r1; ++r) {
        double yv = 0.0;
        if (!readColScalar(yCol, r, yv))
            continue;
        double xv = double(r + 1);
        if (xCol && !readColScalar(xCol, r, xv))
            continue;
        if (xv < xFrom || xv > xTo)
            continue;
        pts.emplace_back(xv, yv, size_t(r));
    }

    if (sortByX) {
        std::stable_sort(pts.begin(), pts.end(),
                         [](const auto &a, const auto &b) { return std::get<0>(a) < std::get<0>(b); });
    }

    outX.reserve(pts.size());
    outY.reserve(pts.size());
    outIndices.reserve(pts.size());
    for (const auto &pt : pts) {
        outX.push_back(std::get<0>(pt));
        outY.push_back(std::get<1>(pt));
        outIndices.push_back(std::get<2>(pt));
    }
    return !outX.empty();
}

Table *RecalcManager::createWorkbookResultSheet(ApplicationWindow *app, Table *srcTable,
                                                const QString &sheetPrefix, int rows, int cols,
                                                const QString &windowLabel, bool activateSheet)
{
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    if (!app)
        return nullptr;

    const QString cleanPrefix = sheetPrefix.trimmed().isEmpty()
            ? QStringLiteral("Result")
            : WorkbookManager::sanitizeName(sheetPrefix.trimmed());
    const QPointer<MyWidget> before = activateSheet ? nullptr : app->activeWindow();

    Table *sheet = nullptr;
    if (srcTable) {
        if (WorkbookManager *wm = WorkbookManager::instance(app)) {
            QString bkName = wm->bookOf(srcTable);
            if (bkName.isEmpty() && app->isOriginProUiStyle()) {
                bkName = wm->createBookFromTables(srcTable->name(), QList<Table *>() << srcTable,
                                                  srcTable);
            }
            if (!bkName.isEmpty()) {
                QSet<QString> usedLabelsLower;
                for (Table *s : wm->sheets(bkName)) {
                    if (s)
                        usedLabelsLower.insert(wm->sheetDisplayLabel(s).toLower());
                }
                QString targetLabel;
                for (int n = 1;; ++n) {
                    const QString cand = cleanPrefix + QString::number(n);
                    if (!usedLabelsLower.contains(cand.toLower())
                        && !app->alreadyUsedName(bkName + QLatin1Char('_') + cand)
                        && !app->alreadyUsedName(bkName + QLatin1Char('-') + cand)) {
                        targetLabel = cand;
                        break;
                    }
                }
                sheet = wm->addSheet(bkName, targetLabel, -1, activateSheet);
                if (sheet) {
                    sheet->setNumRows(std::max(1, rows));
                    sheet->setNumCols(std::max(1, cols));
                    if (!activateSheet && wm->currentSheet(bkName) != srcTable)
                        wm->setCurrentSheet(srcTable, false);
                }
            }
        }
    }

    if (!sheet) {
        const QString name = app->generateUniqueName(cleanPrefix);
        sheet = app->newTable(name, std::max(1, rows), std::max(1, cols));
    }
    if (!sheet)
        return nullptr;

    if (!windowLabel.isEmpty())
        sheet->setWindowLabel(windowLabel);

    for (int c = 0; c < sheet->numCols(); ++c)
        sheet->setColName(c, future::Table::originColumnLetter(c));

    // A new window becomes the active one; the next Undo and the next edit belong to the window
    // the analysis was started from.
    if (before && app->activeWindow() != before)
        app->activateSubWindow(before);

    return sheet;
}

void RecalcManager::copySourceXColumn(const Column *srcX, Column *dstX,
                                      const std::vector<double> &xVals)
{
    if (!dstX)
        return;
    const int n = static_cast<int>(xVals.size());
    if (srcX && srcX->columnMode() == SciDAVis::ColumnMode::DateTime) {
        dstX->setColumnMode(SciDAVis::ColumnMode::DateTime);
        if (auto *srcFmt = qobject_cast<DateTime2StringFilter *>(
                    const_cast<Column *>(srcX)->outputFilter())) {
            if (auto *dstFmt = qobject_cast<DateTime2StringFilter *>(dstX->outputFilter()))
                dstFmt->setFormat(srcFmt->format());
        }
        ScopedColumnFill fill({ dstX });
        for (int i = 0; i < n; ++i)
            dstX->setDateTimeAt(i, NumericDateTimeBaseFilter::axisDateTime(xVals[size_t(i)]));
    } else {
        dstX->setColumnMode(SciDAVis::ColumnMode::Numeric);
        ScopedColumnFill fill({ dstX });
        for (int i = 0; i < n; ++i)
            dstX->setValueAt(i, xVals[size_t(i)]);
    }
    dstX->setPlotDesignation(SciDAVis::X);
    if (srcX) {
        if (!srcX->longName().trimmed().isEmpty())
            dstX->setLongName(srcX->longName());
        if (!srcX->units().trimmed().isEmpty())
            dstX->setUnits(srcX->units());
    }
}

Table *RecalcManager::writeFitResultSheet(ApplicationWindow *app, Table *srcTable,
                                          const QString &sheetPrefix, const QString &title,
                                          const QStringList &paramNames,
                                          const std::vector<double> &values,
                                          const std::vector<double> &errors, double r2,
                                          double chi2dof, int dof, double rss, bool activateSheet)
{
    const int p = static_cast<int>(values.size());
    if (!app || p <= 0)
        return nullptr;
    const ScopedProjectUndoStep oneStep(app->project());

    const int nRows = p + 4;
    Table *sheet = createWorkbookResultSheet(app, srcTable, sheetPrefix, nRows, 3, title,
                                             activateSheet);
    if (!sheet)
        return nullptr;

    sheet->setColumnType(0, SciDAVis::ColumnMode::Text);
    sheet->setColumnType(1, SciDAVis::ColumnMode::Numeric);
    sheet->setColumnType(2, SciDAVis::ColumnMode::Numeric);
    sheet->setColPlotDesignation(0, SciDAVis::X);
    sheet->setColPlotDesignation(1, SciDAVis::Y);
    sheet->setColPlotDesignation(2, SciDAVis::yErr);
    sheet->column(0)->setLongName(QObject::tr("Parameter"));
    sheet->column(1)->setLongName(QObject::tr("Value"));
    sheet->column(2)->setLongName(QObject::tr("Standard Error"));

    for (int i = 0; i < p; ++i) {
        const QString nm = (i < paramNames.size()) ? paramNames[i]
                                                   : QStringLiteral("p%1").arg(i + 1);
        sheet->column(0)->setTextAt(i, nm);
        if (std::isfinite(values[size_t(i)]))
            sheet->column(1)->setValueAt(i, values[size_t(i)]);
        else
            sheet->column(1)->setInvalid(i, true);
        if (size_t(i) < errors.size() && std::isfinite(errors[size_t(i)]))
            sheet->column(2)->setValueAt(i, errors[size_t(i)]);
        else
            sheet->column(2)->setInvalid(i, true);
    }

    sheet->column(0)->setTextAt(p, QObject::tr("R^2 (COD)"));
    if (std::isfinite(r2))
        sheet->column(1)->setValueAt(p, r2);
    else
        sheet->column(1)->setInvalid(p, true);
    sheet->column(2)->setInvalid(p, true);

    sheet->column(0)->setTextAt(p + 1, QObject::tr("Reduced Chi^2"));
    if (std::isfinite(chi2dof))
        sheet->column(1)->setValueAt(p + 1, chi2dof);
    else
        sheet->column(1)->setInvalid(p + 1, true);
    sheet->column(2)->setInvalid(p + 1, true);

    sheet->column(0)->setTextAt(p + 2, QObject::tr("RSS"));
    if (std::isfinite(rss))
        sheet->column(1)->setValueAt(p + 2, rss);
    else
        sheet->column(1)->setInvalid(p + 2, true);
    sheet->column(2)->setInvalid(p + 2, true);

    sheet->column(0)->setTextAt(p + 3, QObject::tr("Degrees of freedom"));
    sheet->column(1)->setValueAt(p + 3, double(std::max(0, dof)));
    sheet->column(2)->setInvalid(p + 3, true);
    // Layout key for the recalculation: the summary rows follow the p parameter rows.
    sheet->setProperty("torigraph_fit_summary_params", p);

    return sheet;
}

Table *RecalcManager::writeCurveResultSheet(ApplicationWindow *app, Table *srcTable,
                                            const QString &sheetPrefix, const QString &title,
                                            const Column *srcXCol, const QString &yLongName,
                                            const QString &yUnits, const std::vector<double> &xVals,
                                            const std::vector<double> &yVals, bool activateSheet)
{
    const int n = static_cast<int>(std::min(xVals.size(), yVals.size()));
    if (!app || n <= 0)
        return nullptr;
    const ScopedProjectUndoStep oneStep(app->project());

    Table *sheet = createWorkbookResultSheet(app, srcTable, sheetPrefix, n, 2, title, activateSheet);
    if (!sheet)
        return nullptr;

    copySourceXColumn(srcXCol, sheet->column(0), xVals);
    if (sheet->column(0)->longName().trimmed().isEmpty())
        sheet->column(0)->setLongName(QObject::tr("X"));

    sheet->setColumnType(1, SciDAVis::ColumnMode::Numeric);
    sheet->setColPlotDesignation(1, SciDAVis::Y);
    sheet->column(1)->setLongName(yLongName.isEmpty() ? title : yLongName);
    if (!yUnits.trimmed().isEmpty())
        sheet->column(1)->setUnits(yUnits);
    ScopedColumnFill fill({ sheet->column(1) });
    for (int i = 0; i < n; ++i) {
        if (std::isfinite(yVals[size_t(i)]))
            sheet->column(1)->setValueAt(i, yVals[size_t(i)]);
        else
            sheet->column(1)->setInvalid(i, true);
    }
    fill.finish();
    if (auto *d2s = qobject_cast<Double2StringFilter *>(sheet->column(1)->outputFilter())) {
        d2s->setNumericFormat('g');
        d2s->setNumDigits(6);
    }
    return sheet;
}

void RecalcManager::recordLastAnalysisTool(const QString &toolId, const QVariantMap &settings)
{
    if (toolId.trimmed().isEmpty())
        return;
    ApplicationWindow::getSettings().setValue(QStringLiteral("Analysis/LastToolId"),
                                              toolId.trimmed());
    DialogThemeManager::saveTheme(toolId.trimmed(), QStringLiteral("<Last used>"), settings);
}

QString RecalcManager::lastAnalysisToolId()
{
    return ApplicationWindow::getSettings()
            .value(QStringLiteral("Analysis/LastToolId"))
            .toString()
            .trimmed();
}

QVariantMap RecalcManager::lastAnalysisSettings(const QString &toolId)
{
    return DialogThemeManager::loadTheme(toolId.trimmed(), QStringLiteral("<Last used>"));
}

// ============================================================================
// XFunctionDialogFrame Implementation (A-10, C-59, A-11, A-39)
// ============================================================================

XFunctionDialogFrame::XFunctionDialogFrame(const QString &toolId, ApplicationWindow *app,
                                           QWidget *dialogParent, bool showRangeBounds,
                                           bool showPlotResultCheck, bool defaultPlotResult)
    : QObject(dialogParent),
      d_tool_id(toolId),
      d_app(app),
      d_dlg(dialogParent),
      d_show_range(showRangeBounds),
      d_show_plot_check(showPlotResultCheck),
      d_default_plot_result(defaultPlotResult)
{
}

void XFunctionDialogFrame::addToLayout(QVBoxLayout *parentLayout, QWidget *settingsGroup)
{
    if (!parentLayout || !d_dlg)
        return;

    d_dlg->setMinimumWidth(qMax(d_dlg->minimumWidth(), 560));

    // 1. Top bar: Dialog Theme + Recalculation Mode
    QHBoxLayout *topBar = new QHBoxLayout();
    topBar->addWidget(new QLabel(tr("Dialog Theme:"), d_dlg));
    d_theme_combo = new QComboBox(d_dlg);
    d_theme_combo->setObjectName(QStringLiteral("xfThemeCombo_") + d_tool_id);
    d_theme_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    d_theme_combo->setMinimumContentsLength(16);
    d_theme_combo->setMinimumWidth(195);
    d_theme_combo->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Fixed);
    topBar->addWidget(d_theme_combo, 1);

    QPushButton *btnSaveTheme = new QPushButton(tr("Save..."), d_dlg);
    btnSaveTheme->setObjectName(QStringLiteral("xfSaveThemeBtn_") + d_tool_id);
    QPushButton *btnManageTheme = new QPushButton(tr("Manage..."), d_dlg);
    btnManageTheme->setObjectName(QStringLiteral("xfManageThemeBtn_") + d_tool_id);
    topBar->addWidget(btnSaveTheme);
    topBar->addWidget(btnManageTheme);

    topBar->addSpacing(10);
    topBar->addWidget(new QLabel(tr("Recalculate:"), d_dlg));
    d_recalc_combo = new QComboBox(d_dlg);
    d_recalc_combo->setObjectName(QStringLiteral("xfRecalcCombo_") + d_tool_id);
    d_recalc_combo->addItem(tr("Auto"), int(RecalcManager::Auto));
    d_recalc_combo->addItem(tr("Manual"), int(RecalcManager::Manual));
    d_recalc_combo->addItem(tr("None"), int(RecalcManager::Disabled));
    if (d_app) {
        const int idx = d_recalc_combo->findData(int(RecalcManager::instance(d_app)->recalcMode()));
        if (idx >= 0)
            d_recalc_combo->setCurrentIndex(idx);
    }
    topBar->addWidget(d_recalc_combo);
    parentLayout->addLayout(topBar);

    // 2. Input Data & Range Group
    QGroupBox *gbInput = new QGroupBox(tr("Input Data"), d_dlg);
    gbInput->setObjectName(QStringLiteral("xfInputGroup_") + d_tool_id);
    QVBoxLayout *inLay = new QVBoxLayout(gbInput);

    d_curve_row_widget = new QWidget(gbInput);
    QFormLayout *curveForm = new QFormLayout(d_curve_row_widget);
    curveForm->setContentsMargins(0, 0, 0, 0);
    d_curve_combo = new QComboBox(d_curve_row_widget);
    d_curve_combo->setObjectName(QStringLiteral("xfCurveCombo_") + d_tool_id);
    curveForm->addRow(tr("Curve:"), d_curve_combo);
    inLay->addWidget(d_curve_row_widget);

    d_table_rows_widget = new QWidget(gbInput);
    QGridLayout *tblGrid = new QGridLayout(d_table_rows_widget);
    tblGrid->setContentsMargins(0, 0, 0, 0);
    tblGrid->addWidget(new QLabel(tr("Worksheet:"), d_table_rows_widget), 0, 0);
    d_table_combo = new QComboBox(d_table_rows_widget);
    d_table_combo->setObjectName(QStringLiteral("xfTableCombo_") + d_tool_id);
    tblGrid->addWidget(d_table_combo, 0, 1, 1, 3);

    tblGrid->addWidget(new QLabel(tr("X Column:"), d_table_rows_widget), 1, 0);
    d_xcol_combo = new QComboBox(d_table_rows_widget);
    d_xcol_combo->setObjectName(QStringLiteral("xfXColCombo_") + d_tool_id);
    tblGrid->addWidget(d_xcol_combo, 1, 1);

    tblGrid->addWidget(new QLabel(tr("Y Column:"), d_table_rows_widget), 1, 2);
    d_ycol_combo = new QComboBox(d_table_rows_widget);
    d_ycol_combo->setObjectName(QStringLiteral("xfYColCombo_") + d_tool_id);
    tblGrid->addWidget(d_ycol_combo, 1, 3);

    tblGrid->addWidget(new QLabel(tr("Rows From:"), d_table_rows_widget), 2, 0);
    d_row_from = new QSpinBox(d_table_rows_widget);
    d_row_from->setObjectName(QStringLiteral("xfRowFromSpin_") + d_tool_id);
    d_row_from->setMinimum(1);
    d_row_from->setMaximum(10000000);
    tblGrid->addWidget(d_row_from, 2, 1);

    tblGrid->addWidget(new QLabel(tr("To:"), d_table_rows_widget), 2, 2);
    d_row_to = new QSpinBox(d_table_rows_widget);
    d_row_to->setObjectName(QStringLiteral("xfRowToSpin_") + d_tool_id);
    d_row_to->setMinimum(1);
    d_row_to->setMaximum(10000000);
    tblGrid->addWidget(d_row_to, 2, 3);

    d_rows_note = new QLabel(d_table_rows_widget);
    d_rows_note->setObjectName(QStringLiteral("xfRowsNote_") + d_tool_id);
    d_rows_note->setWordWrap(true);
    d_rows_note->setStyleSheet(QStringLiteral("color: #B45309;"));
    d_rows_note->hide();
    tblGrid->addWidget(d_rows_note, 3, 0, 1, 4);
    inLay->addWidget(d_table_rows_widget);

    if (d_show_range) {
        QHBoxLayout *rngLay = new QHBoxLayout();
        rngLay->addWidget(new QLabel(tr("Xmin:"), gbInput));
        d_from_edit = new QLineEdit(QStringLiteral("0"), gbInput);
        d_from_edit->setObjectName(QStringLiteral("xfFromEdit_") + d_tool_id);
        rngLay->addWidget(d_from_edit, 1);
        rngLay->addWidget(new QLabel(tr("Xmax:"), gbInput));
        d_to_edit = new QLineEdit(QStringLiteral("1"), gbInput);
        d_to_edit->setObjectName(QStringLiteral("xfToEdit_") + d_tool_id);
        rngLay->addWidget(d_to_edit, 1);

        d_range_menu_btn = new QToolButton(gbInput);
        d_range_menu_btn->setObjectName(QStringLiteral("xfRangeMenuBtn_") + d_tool_id);
        d_range_menu_btn->setText(QStringLiteral("\u25BC"));
        d_range_menu_btn->setToolTip(tr("Input Range Options"));
        d_range_menu_btn->setPopupMode(QToolButton::InstantPopup);
        QMenu *rngMenu = new QMenu(d_range_menu_btn);
        QAction *actFull = rngMenu->addAction(tr("Full Data Range"));
        QAction *actSel = rngMenu->addAction(tr("Select Range on Graph"));
        connect(actFull, &QAction::triggered, this,
                &XFunctionDialogFrame::updateRangeFromCurrentSelection);
        connect(actSel, &QAction::triggered, this, [this]() {
            if (!d_graph || !d_app)
                return;
            if (MultiLayer *ml = d_graph->multiLayerParent()) {
                d_app->activateSubWindow(ml);
                ml->setActiveGraph(d_graph.data());
            }
            d_app->showRangeSelectors();
        });
        d_range_menu_btn->setMenu(rngMenu);
        rngLay->addWidget(d_range_menu_btn);
        inLay->addLayout(rngLay);
    }
    parentLayout->addWidget(gbInput);

    // 3. Operation-specific Settings Group
    if (settingsGroup)
        parentLayout->addWidget(settingsGroup);

    // 4. Output Destination Group
    QGroupBox *gbOut = new QGroupBox(tr("Output"), d_dlg);
    gbOut->setObjectName(QStringLiteral("xfOutputGroup_") + d_tool_id);
    QFormLayout *outForm = new QFormLayout(gbOut);
    d_output_combo = new QComboBox(gbOut);
    d_output_combo->setObjectName(QStringLiteral("xfOutputCombo_") + d_tool_id);
    d_output_combo->addItem(tr("Source Workbook (New Sheet)"), int(OutputSourceWorkbookSheet));
    d_output_combo->addItem(tr("New Workbook"), int(OutputNewWorkbook));
    d_output_combo->addItem(tr("None (Graph / Log Only)"), int(OutputNone));
    outForm->addRow(tr("Output Sheet:"), d_output_combo);

    if (d_show_plot_check) {
        d_plot_result_check = new QCheckBox(tr("Plot Result Curve on Graph"), gbOut);
        d_plot_result_check->setObjectName(QStringLiteral("xfPlotResultCheck_") + d_tool_id);
        d_plot_result_check->setChecked(d_default_plot_result);
        outForm->addRow(QString(), d_plot_result_check);
    }

    d_write_log_check = new QCheckBox(tr("Write Summary to Results Log"), gbOut);
    d_write_log_check->setObjectName(QStringLiteral("xfWriteLogCheck_") + d_tool_id);
    d_write_log_check->setChecked(d_app ? d_app->writeFitResultsToLog : true);
    outForm->addRow(QString(), d_write_log_check);
    parentLayout->addWidget(gbOut);

    refreshThemeCombo();

    connect(d_curve_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &XFunctionDialogFrame::onCurveChanged);
    connect(d_table_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &XFunctionDialogFrame::onTableChanged);
    connect(d_xcol_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                updatePlotResultCheck();
                updateRangeFromCurrentSelection();
                emit inputSelectionChanged();
            });
    connect(d_ycol_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
                updateRangeFromCurrentSelection();
                emit inputSelectionChanged();
            });
    for (QSpinBox *row : { d_row_from, d_row_to }) {
        connect(row, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
            d_rows_note->hide(); // the user has chosen the rows
            updateRangeFromCurrentSelection();
        });
    }
    connect(d_theme_combo, QOverload<int>::of(&QComboBox::activated), this,
            &XFunctionDialogFrame::onThemeActivated);
    connect(btnSaveTheme, &QPushButton::clicked, this,
            &XFunctionDialogFrame::onSaveThemeClicked);
    connect(btnManageTheme, &QPushButton::clicked, this,
            &XFunctionDialogFrame::onManageThemesClicked);
}

void XFunctionDialogFrame::initializeInput(Graph *g, Table *activeTbl)
{
    d_graph = g;
    const bool hasGraph = (g != nullptr && g->validCurvesDataSize());
    if (d_curve_row_widget)
        d_curve_row_widget->setVisible(hasGraph);
    if (d_table_rows_widget)
        d_table_rows_widget->setVisible(!hasGraph);

    if (hasGraph) {
        QSignalBlocker b(d_curve_combo);
        d_curve_combo->clear();
        d_curve_combo->addItems(g->analysableCurvesList());
        const QString sel = g->selectedCurveTitle();
        if (!sel.isEmpty()) {
            const int idx = d_curve_combo->findText(sel);
            if (idx >= 0)
                d_curve_combo->setCurrentIndex(idx);
        }
        connect(g, &Graph::dataRangeChanged, this, &XFunctionDialogFrame::onGraphDataRangeChanged,
                Qt::UniqueConnection);
        updateRangeFromCurrentSelection();
    } else {
        populateTablesAndCols(activeTbl);
        updateRangeFromCurrentSelection();
    }
    updatePlotResultCheck();
}

void XFunctionDialogFrame::setActiveCurveName(const QString &curveName)
{
    if (!d_curve_combo || curveName.isEmpty())
        return;
    const int idx = d_curve_combo->findText(curveName);
    if (idx >= 0) {
        d_curve_combo->setCurrentIndex(idx);
        updateRangeFromCurrentSelection();
    }
}

void XFunctionDialogFrame::populateTablesAndCols(Table *preferredTbl)
{
    if (!d_table_combo || !d_app)
        return;
    QSignalBlocker bt(d_table_combo);
    d_table_combo->clear();
    QList<Table *> tables;
    WorkbookManager *wm = WorkbookManager::instance(d_app);
    for (MyWidget *w : d_app->windowsList()) {
        if (auto *t = qobject_cast<Table *>(w)) {
            const bool inBook = wm && !wm->bookOf(t).isEmpty();
            if (!d_app->hidden(t) || t == preferredTbl || inBook)
                tables.append(t);
        }
    }
    int selIdx = 0;
    for (int i = 0; i < tables.size(); ++i) {
        Table *t = tables[i];
        d_table_combo->addItem(t->name(), QVariant::fromValue(QPointer<Table>(t)));
        if (t == preferredTbl)
            selIdx = i;
    }
    if (!tables.isEmpty())
        d_table_combo->setCurrentIndex(selIdx);
    onTableChanged(d_table_combo->currentIndex());
}

void XFunctionDialogFrame::onTableChanged(int)
{
    Table *t = selectedTable();
    QSignalBlocker bx(d_xcol_combo);
    QSignalBlocker by(d_ycol_combo);
    QSignalBlocker br1(d_row_from);
    QSignalBlocker br2(d_row_to);
    d_xcol_combo->clear();
    d_ycol_combo->clear();
    if (!t)
        return;

    d_xcol_combo->addItem(tr("(Row Index)"), RecalcManager::rowIndexColumn());
    int defaultXIdx = 0;
    int defaultYIdx = -1;
    const QStringList selY = t->selectedYColumns();
    QString preferredYShort = !selY.isEmpty() ? t->colLabel(t->colIndex(selY.first())) : QString();

    for (int c = 0; c < t->numCols(); ++c) {
        Column *col = t->column(c);
        if (!col)
            continue;
        const QString shortNm = col->name();
        const QString disp = col->longName().trimmed().isEmpty()
                ? shortNm
                : QStringLiteral("%1 (%2)").arg(shortNm, col->longName().trimmed());
        d_xcol_combo->addItem(disp, shortNm);
        if (t->colPlotDesignation(c) == SciDAVis::X && defaultXIdx == 0)
            defaultXIdx = d_xcol_combo->count() - 1;

        if (t->colPlotDesignation(c) != SciDAVis::X) {
            d_ycol_combo->addItem(disp, shortNm);
            if (!preferredYShort.isEmpty() && shortNm == preferredYShort)
                defaultYIdx = d_ycol_combo->count() - 1;
            else if (defaultYIdx < 0 && t->colPlotDesignation(c) == SciDAVis::Y)
                defaultYIdx = d_ycol_combo->count() - 1;
        }
    }
    if (d_ycol_combo->count() == 0) {
        for (int c = 0; c < t->numCols(); ++c) {
            if (Column *col = t->column(c))
                d_ycol_combo->addItem(col->name(), col->name());
        }
    }
    if (defaultYIdx >= 0) {
        d_ycol_combo->setCurrentIndex(defaultYIdx);
        const int yi = t->colIndex(d_ycol_combo->currentData().toString());
        const int assocX = (yi >= 0) ? t->colX(yi) : -1;
        if (assocX >= 0) {
            const int xItem = d_xcol_combo->findData(t->colLabel(assocX));
            if (xItem >= 0)
                defaultXIdx = xItem;
        }
    }
    d_xcol_combo->setCurrentIndex(defaultXIdx);
    updatePlotResultCheck();

    const int maxRows = std::max(1, t->numRows());
    d_row_from->setRange(1, maxRows);
    d_row_to->setRange(1, maxRows);
    QString unselected;
    if (t->selectedRowCount(false) >= 2) {
        d_row_from->setValue(t->firstSelectedRow(false) + 1);
        d_row_to->setValue(t->lastSelectedRow(false) + 1);
        unselected = t->unselectedRowsBetween();
    } else {
        d_row_from->setValue(1);
        d_row_to->setValue(maxRows);
    }
    d_rows_note->setText(unselected.isEmpty()
                                 ? QString()
                                 : tr("Rows %1 are not selected but lie in this range and are "
                                      "included. Mask the rows to leave out.")
                                           .arg(unselected));
    d_rows_note->setVisible(!unselected.isEmpty());
    updateRangeFromCurrentSelection();
    emit inputSelectionChanged();
}

void XFunctionDialogFrame::onCurveChanged(int)
{
    updateRangeFromCurrentSelection();
    emit inputSelectionChanged();
}

void XFunctionDialogFrame::onGraphDataRangeChanged()
{
    if (!d_graph)
        return;
    const double s = d_graph->selectedXStartValue();
    const double e = d_graph->selectedXEndValue();
    applyRangeDisplay(qMin(s, e), qMax(s, e));
    d_range_auto = false; // a range picked with the data selectors is the user's choice
}

void XFunctionDialogFrame::updateRangeFromCurrentSelection()
{
    if (!d_show_range)
        return;
    if (d_graph) {
        const QString cName = selectedCurveName();
        const int ci = d_graph->curveIndex(cName);
        if (ci >= 0) {
            double s = 0.0, e = 1.0;
            d_graph->range(ci, s, e);
            applyRangeDisplay(qMin(s, e), qMax(s, e));
            // Graph::range() returns the span of the data selectors when they sit on this
            // curve. A span narrower than the curve is the user's choice and is stored with the
            // link; only the whole curve is left automatic (R2C-02).
            bool wholeCurve = true;
            if (d_graph->rangeSelectorsEnabled()) {
                if (QwtPlotCurve *c = d_graph->curve(ci)) {
                    if (c->dataSize() > 0) {
                        const PlotCurve::DataBounds data = PlotCurve::rawDataBounds(c);
                        wholeCurve = qMin(s, e) <= data.minX && qMax(s, e) >= data.maxX;
                    }
                }
            }
            d_range_auto = wholeCurve;
        }
    } else if (Table *t = selectedTable()) {
        std::vector<double> xv, yv;
        std::vector<size_t> idx;
        if (RecalcManager::readTableXYData(
                    t, selectedXColumnName(), selectedYColumnName(), selectedStartRow(),
                    selectedEndRow(), -std::numeric_limits<double>::infinity(),
                    std::numeric_limits<double>::infinity(), false, xv, yv, idx)) {
            auto mm = std::minmax_element(xv.cbegin(), xv.cend());
            applyRangeDisplay(*mm.first, *mm.second);
            d_range_auto = true;
        }
    }
}

void XFunctionDialogFrame::applyRangeDisplay(double lo, double hi)
{
    if (!d_from_edit || !d_to_edit)
        return;
    if (lo > hi)
        std::swap(lo, hi);
    d_exact_from = lo;
    d_exact_to = hi;
    const double span = hi - lo;
    d_default_from_text = RecalcManager::formatNaturalRangeBound(lo, span, 6);
    d_default_to_text = RecalcManager::formatNaturalRangeBound(hi, span, 6);
    d_from_edit->setText(d_default_from_text);
    d_to_edit->setText(d_default_to_text);
}

void XFunctionDialogFrame::setRangeFromExact(double lo, double hi)
{
    applyRangeDisplay(lo, hi);
    d_range_auto = false;
}

bool XFunctionDialogFrame::isRangeAuto() const
{
    if (!d_from_edit || !d_to_edit)
        return true;
    return d_range_auto && d_from_edit->text().trimmed() == d_default_from_text
            && d_to_edit->text().trimmed() == d_default_to_text;
}

bool XFunctionDialogFrame::rowsRunToEnd() const
{
    return !d_row_to || d_row_to->value() >= d_row_to->maximum();
}

void XFunctionDialogFrame::writeRangeParams(QVariantMap &params, double xFrom, double xTo,
                                            bool worksheetInput) const
{
    if (isRangeAuto()) {
        params.remove(QStringLiteral("xFrom"));
        params.remove(QStringLiteral("xTo"));
        params.insert(QStringLiteral("autoRange"), true);
    } else {
        params.insert(QStringLiteral("xFrom"), xFrom);
        params.insert(QStringLiteral("xTo"), xTo);
    }
    if (worksheetInput) {
        params.insert(QStringLiteral("xCol"), selectedXColumnName());
        params.insert(QStringLiteral("yCol"), selectedYColumnName());
        params.insert(QStringLiteral("startRow"), selectedStartRow());
        params.insert(QStringLiteral("endRow"), rowsRunToEnd() ? -1 : selectedEndRow());
    }
}

double XFunctionDialogFrame::effectiveFrom(bool *ok) const
{
    if (ok)
        *ok = true;
    if (!d_from_edit)
        return d_exact_from;
    const QString txt = d_from_edit->text().trimmed();
    if (txt == d_default_from_text && std::isfinite(d_exact_from))
        return d_exact_from;
    double v = 0.0;
    const bool parsed = RecalcManager::parseRangeScalar(txt, &v);
    if (ok)
        *ok = parsed;
    return parsed ? v : d_exact_from;
}

double XFunctionDialogFrame::effectiveTo(bool *ok) const
{
    if (ok)
        *ok = true;
    if (!d_to_edit)
        return d_exact_to;
    const QString txt = d_to_edit->text().trimmed();
    if (txt == d_default_to_text && std::isfinite(d_exact_to))
        return d_exact_to;
    double v = 0.0;
    const bool parsed = RecalcManager::parseRangeScalar(txt, &v);
    if (ok)
        *ok = parsed;
    return parsed ? v : d_exact_to;
}

Table *XFunctionDialogFrame::selectedTable() const
{
    if (d_graph)
        return RecalcManager::sourceTableForCurve(d_graph.data(), selectedCurveName());
    if (!d_table_combo)
        return nullptr;
    // An undone or deleted worksheet may live on in the undo history without being in the project.
    Table *t = d_table_combo->currentData().value<QPointer<Table>>().data();
    return (t && d_app && d_app->windowsList().contains(t)) ? t : nullptr;
}

bool XFunctionDialogFrame::checkInput()
{
    if (d_graph || selectedTable())
        return true;
    QPointer<XFunctionDialogFrame> self(this);
    SafeModal::warning(d_dlg, tr("Input error"),
                       tr("The worksheet or graph to analyze no longer exists. Please select a "
                          "worksheet."));
    if (self)
        initializeInput(nullptr, nullptr);
    return false;
}

QString XFunctionDialogFrame::selectedCurveName() const
{
    return d_curve_combo ? d_curve_combo->currentText() : QString();
}

QString XFunctionDialogFrame::selectedXColumnName() const
{
    return d_xcol_combo ? d_xcol_combo->currentData().toString() : QString();
}

QString XFunctionDialogFrame::selectedYColumnName() const
{
    return d_ycol_combo ? d_ycol_combo->currentData().toString() : QString();
}

int XFunctionDialogFrame::selectedStartRow() const
{
    return d_row_from ? (d_row_from->value() - 1) : 0;
}

int XFunctionDialogFrame::selectedEndRow() const
{
    return d_row_to ? (d_row_to->value() - 1) : -1;
}

RecalcManager::RecalcMode XFunctionDialogFrame::selectedRecalcMode() const
{
    if (!d_recalc_combo)
        return RecalcManager::Auto;
    return static_cast<RecalcManager::RecalcMode>(d_recalc_combo->currentData().toInt());
}

void XFunctionDialogFrame::setSelectedRecalcMode(RecalcManager::RecalcMode mode)
{
    if (!d_recalc_combo)
        return;
    const int idx = d_recalc_combo->findData(int(mode));
    if (idx >= 0)
        d_recalc_combo->setCurrentIndex(idx);
}

XFunctionDialogFrame::OutputDestination XFunctionDialogFrame::outputDestination() const
{
    if (!d_output_combo)
        return OutputSourceWorkbookSheet;
    return static_cast<OutputDestination>(d_output_combo->currentData().toInt());
}

void XFunctionDialogFrame::setOutputDestination(OutputDestination dest)
{
    if (!d_output_combo)
        return;
    const int idx = d_output_combo->findData(int(dest));
    if (idx >= 0)
        d_output_combo->setCurrentIndex(idx);
}

bool XFunctionDialogFrame::plotResultToGraph() const
{
    if (!d_plot_result_check)
        return d_default_plot_result;
    return d_plot_result_check->isChecked()
            && d_plot_result_check->isEnabledTo(d_plot_result_check->parentWidget());
}

void XFunctionDialogFrame::setPlotsWorksheetInput(bool on)
{
    d_plots_worksheet = on;
    updatePlotResultCheck();
}

void XFunctionDialogFrame::updatePlotResultCheck()
{
    // A curve has an X column: a result over the row numbers cannot be drawn either.
    if (d_plot_result_check)
        d_plot_result_check->setEnabled(
                d_graph
                || (d_plots_worksheet && selectedXColumnName() != RecalcManager::rowIndexColumn()));
}

void XFunctionDialogFrame::setPlotResultToGraph(bool on)
{
    if (d_plot_result_check)
        d_plot_result_check->setChecked(on);
}

bool XFunctionDialogFrame::writeToLog() const
{
    return d_write_log_check ? d_write_log_check->isChecked() : true;
}

void XFunctionDialogFrame::setWriteToLog(bool on)
{
    if (d_write_log_check)
        d_write_log_check->setChecked(on);
}

void XFunctionDialogFrame::writeCommonTheme(QVariantMap &map) const
{
    map.insert(QStringLiteral("recalcMode"), int(selectedRecalcMode()));
    map.insert(QStringLiteral("outputDestination"), int(outputDestination()));
    map.insert(QStringLiteral("plotResult"),
               d_plot_result_check ? d_plot_result_check->isChecked() : d_default_plot_result);
    map.insert(QStringLiteral("writeToLog"), writeToLog());
}

void XFunctionDialogFrame::applyCommonTheme(const QVariantMap &map)
{
    if (map.contains(QStringLiteral("recalcMode")))
        setSelectedRecalcMode(
                static_cast<RecalcManager::RecalcMode>(map.value(QStringLiteral("recalcMode")).toInt()));
    if (map.contains(QStringLiteral("outputDestination")))
        setOutputDestination(static_cast<OutputDestination>(
                map.value(QStringLiteral("outputDestination")).toInt()));
    if (map.contains(QStringLiteral("plotResult")))
        setPlotResultToGraph(map.value(QStringLiteral("plotResult")).toBool());
    if (map.contains(QStringLiteral("writeToLog")))
        setWriteToLog(map.value(QStringLiteral("writeToLog")).toBool());
}

void XFunctionDialogFrame::refreshThemeCombo()
{
    if (!d_theme_combo)
        return;
    QSignalBlocker b(d_theme_combo);
    d_theme_combo->clear();
    d_theme_combo->addItem(tr("<Dialog Default>"), QString());
    for (const QString &name : DialogThemeManager::themeNames(d_tool_id))
        d_theme_combo->addItem(name, name);
}

void XFunctionDialogFrame::onThemeActivated(int idx)
{
    if (!d_theme_combo || idx <= 0)
        return;
    const QString name = d_theme_combo->itemData(idx).toString();
    const QVariantMap s = DialogThemeManager::loadTheme(d_tool_id, name);
    if (!s.isEmpty()) {
        applyCommonTheme(s);
        emit themeLoaded(s);
    }
}

void XFunctionDialogFrame::onSaveThemeClicked()
{
    QPointer<XFunctionDialogFrame> self(this);
    QPointer<QWidget> dlgGuard(d_dlg);
    QPointer<QComboBox> comboGuard(d_theme_combo);
    const QString toolId = d_tool_id;
    bool ok = false;
    const QString name = SafeModal::getText(dlgGuard.data(), tr("Save Dialog Theme"),
                                            tr("Theme name:"), QLineEdit::Normal,
                                            QString(), &ok);
    const QString trimmedName = name.trimmed();
    if (!ok || trimmedName.isEmpty() || !self || !dlgGuard)
        return;
    QVariantMap s;
    self->writeCommonTheme(s);
    emit self->themeRequestedForSave(s);
    if (!self)
        return;
    DialogThemeManager::saveTheme(toolId, trimmedName, s);
    self->refreshThemeCombo();
    if (!comboGuard)
        return;
    const int idx = comboGuard->findData(trimmedName);
    if (idx >= 0)
        comboGuard->setCurrentIndex(idx);
}

void XFunctionDialogFrame::onManageThemesClicked()
{
    QPointer<XFunctionDialogFrame> self(this);
    DialogThemeManager::showManageThemesDialog(d_dlg, d_tool_id);
    if (!self)
        return;
    self->refreshThemeCombo();
}

// ============================================================================
// LinearFitXDialog (A-10, A-11, A-39)
// ============================================================================

LinearFitXDialog::LinearFitXDialog(ApplicationWindow *app, Graph *g, Table *t, QWidget *parent)
    : QDialog(parent ? parent : app), d_app(app)
{
    setWindowTitle(tr("Linear Fit"));
    setObjectName(QStringLiteral("LinearFitXDialog"));
    setMinimumWidth(460);

    QVBoxLayout *mainLay = new QVBoxLayout(this);
    d_frame = new XFunctionDialogFrame(QStringLiteral("LinearFit"), app, this, true, true,
                                       g != nullptr);

    QGroupBox *gbSet = new QGroupBox(tr("Fit Settings"), this);
    QVBoxLayout *setLay = new QVBoxLayout(gbSet);
    d_apparent_check = new QCheckBox(tr("Apparent Fit (in transformed axis scale)"), gbSet);
    d_apparent_check->setObjectName(QStringLiteral("linFitApparentCheck"));
    d_two_points_check = new QCheckBox(tr("2-Point Fit Curve"), gbSet);
    d_two_points_check->setObjectName(QStringLiteral("linFitTwoPtsCheck"));
    d_two_points_check->setChecked(app ? app->d_2_linear_fit_points : true);
    d_summary_box_check = new QCheckBox(tr("Show Fit Results Box on Graph"), gbSet);
    d_summary_box_check->setObjectName(QStringLiteral("linFitSummaryBoxCheck"));
    d_summary_box_check->setChecked(app ? app->pasteFitResultsToPlot : true);
    setLay->addWidget(d_apparent_check);
    setLay->addWidget(d_two_points_check);
    setLay->addWidget(d_summary_box_check);

    d_frame->addToLayout(mainLay, gbSet);
    d_frame->setPlotsWorksheetInput(true);
    d_frame->initializeInput(g, t);

    QDialogButtonBox *btns =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(btns, &QDialogButtonBox::accepted, this, &LinearFitXDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, this, &LinearFitXDialog::reject);
    mainLay->addWidget(btns);

    connect(d_frame, &XFunctionDialogFrame::themeLoaded, this, &LinearFitXDialog::applySettings);
    connect(d_frame, &XFunctionDialogFrame::themeRequestedForSave, this,
            [this](QVariantMap &out) { out = currentSettings(); });
}

QVariantMap LinearFitXDialog::currentSettings() const
{
    QVariantMap m;
    d_frame->writeCommonTheme(m);
    m.insert(QStringLiteral("apparent"), d_apparent_check->isChecked());
    m.insert(QStringLiteral("twoPoints"), d_two_points_check->isChecked());
    m.insert(QStringLiteral("summaryBox"), d_summary_box_check->isChecked());
    return m;
}

void LinearFitXDialog::applySettings(const QVariantMap &s)
{
    d_frame->applyCommonTheme(s);
    if (s.contains(QStringLiteral("apparent")))
        d_apparent_check->setChecked(s.value(QStringLiteral("apparent")).toBool());
    if (s.contains(QStringLiteral("twoPoints")))
        d_two_points_check->setChecked(s.value(QStringLiteral("twoPoints")).toBool());
    if (s.contains(QStringLiteral("summaryBox")))
        d_summary_box_check->setChecked(s.value(QStringLiteral("summaryBox")).toBool());
}

void LinearFitXDialog::accept()
{
    if (!d_app) {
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

    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("LinearFit"), settings);
    Graph *g = d_frame->graph();
    // The step of the graph comes after (is undone before) the one of the result sheet.
    const ScopedMultiLayerUndoStep graphStep(g ? g->multiLayerParent() : nullptr, tr("Fit Curve"));
    const ScopedProjectUndoStep oneStep(d_app->project());
    const RecalcManager::RecalcMode rMode = d_frame->selectedRecalcMode();

    Table *srcTbl = d_frame->selectedTable();
    const bool wantPlot = d_frame->plotResultToGraph();
    std::unique_ptr<ScopedMultiLayerUndoStep> newGraphStep;
    if (!g && wantPlot && srcTbl) {
        const QString yCol = d_frame->selectedYColumnName();
        if (!yCol.isEmpty()) {
            const QString prefix = srcTbl->name() + QLatin1Char('_');
            MultiLayer *ml = d_app->multilayerPlot(
                    srcTbl, QStringList() << (prefix + yCol), Graph::Scatter,
                    d_frame->selectedStartRow(), d_frame->selectedEndRow(),
                    prefix + d_frame->selectedXColumnName());
            if (ml)
                g = ml->activeGraph();
            newGraphStep.reset(new ScopedMultiLayerUndoStep(ml, tr("Fit Curve")));
        }
    }

    const int pts = d_two_points_check->isChecked() ? 2 : std::max(2, d_app->fitPoints);
    QScopedValueRollback<bool> logGuard(d_app->writeFitResultsToLog, d_frame->writeToLog());

    std::unique_ptr<LinearFit> fitter(new LinearFit(d_app, g));
    fitter->setApparentFit(d_apparent_check->isChecked());
    fitter->scaleErrors(d_app->fit_scale_errors);
    fitter->setOutputPrecision(d_app->fit_output_precision);
    fitter->generateFunction(d_app->generateUniformFitPoints, pts);

    QString curveTitle;
    QStringList curvesBefore;
    bool dataOk = false;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        dataOk = !curveTitle.isEmpty() && fitter->setDataFromCurve(curveTitle, xFrom, xTo);
    } else if (srcTbl) {
        dataOk = fitter->setDataFromTable(srcTbl, d_frame->selectedXColumnName(),
                                          d_frame->selectedYColumnName(), d_frame->selectedStartRow(),
                                          d_frame->selectedEndRow(), xFrom, xTo);
    }

    if (!dataOk || fitter->error())
        return;

    const QVariantMap fitSettings = fitter->settings(false);
    fitter->fit();
    Legend *sumMrk = nullptr;
    if (g && d_summary_box_check->isChecked())
        sumMrk = fitter->insertFitSummaryBoxOnGraph();

    Table *outSheet = nullptr;
    const auto outDest = d_frame->outputDestination();
    if (outDest != XFunctionDialogFrame::OutputNone && !fitter->results().empty()) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl
                : nullptr;
        outSheet = RecalcManager::writeFitResultSheet(
                d_app, targetBookTbl, QStringLiteral("FitLinear"),
                tr("Linear Fit of %1").arg(fitter->sourceDatasetLabel()),
                fitter->parameterNames(), fitter->results(), fitter->errors(), fitter->rSquare(),
                fitter->reducedChiSquare(), fitter->degreesOfFreedom(), fitter->rss(),
                g == nullptr);
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        linkParams.insert(QStringLiteral("points"), pts);
        linkParams.insert(QStringLiteral("apparent"), d_apparent_check->isChecked());
        linkParams.insert(QStringLiteral("fit"), fitSettings);
        d_frame->writeRangeParams(linkParams, xFrom, xTo, g == nullptr);
        if (g) {
            const QStringList curvesAfter = g->curvesList();
            QString outCurveTitle;
            for (int i = curvesAfter.size() - 1; i >= 0; --i) {
                if (!curvesBefore.contains(curvesAfter[i])) {
                    outCurveTitle = curvesAfter[i];
                    break;
                }
            }
            if (!outCurveTitle.isEmpty()) {
                const int linkId = RecalcManager::instance(d_app)->registerLink(
                        d_app, g, srcTbl, curveTitle, outCurveTitle, RecalcManager::OpLinearFit,
                        linkParams, outSheet, rMode);
                linkRegistered = (linkId > 0);
                RecalcManager::instance(d_app)->setLinkSummaryMarker(linkId, sumMrk);
            }
        } else if (outSheet) {
            const QString wsLabel = QStringLiteral("%1:%2")
                                            .arg(d_frame->selectedXColumnName(),
                                                 d_frame->selectedYColumnName());
            const int linkId = RecalcManager::instance(d_app)->registerLink(
                    d_app, nullptr, srcTbl, wsLabel, QString(), RecalcManager::OpLinearFit,
                    linkParams, outSheet, rMode);
            linkRegistered = (linkId > 0);
        }
    }
    if (!linkRegistered && srcTbl && outSheet)
        RecalcManager::instance(d_app)->markStaticResultTable(srcTbl, outSheet, tr("Linear Fit"));

    QDialog::accept();
}

// ============================================================================
// IntegrationXDialog (A-10, A-11, A-39)
// ============================================================================

IntegrationXDialog::IntegrationXDialog(ApplicationWindow *app, Graph *g, Table *t, QWidget *parent)
    : QDialog(parent ? parent : app), d_app(app)
{
    setWindowTitle(tr("Integration Options"));
    setObjectName(QStringLiteral("IntegrationXDialog"));
    setMinimumWidth(460);

    QVBoxLayout *mainLay = new QVBoxLayout(this);
    // A-11: do not overlay integral curve onto source layer by default
    d_frame = new XFunctionDialogFrame(QStringLiteral("Integrate"), app, this, true, true, false);

    QGroupBox *gbSet = new QGroupBox(tr("Integration Settings"), this);
    QFormLayout *form = new QFormLayout(gbSet);
    d_method_combo = new QComboBox(gbSet);
    d_method_combo->setObjectName(QStringLiteral("integMethodCombo"));
    d_method_combo->addItem(tr("Linear"), int(Integration::Linear));
    d_method_combo->addItem(tr("Cubic"), int(Integration::Cubic));
    d_method_combo->addItem(tr("Non-rounded Akima"), int(Integration::Akima));
    form->addRow(tr("Interpolation:"), d_method_combo);

    d_show_formula_check = new QCheckBox(tr("Add Integral Summary to Graph"), gbSet);
    d_show_formula_check->setObjectName(QStringLiteral("integShowSummaryCheck"));
    d_show_formula_check->setChecked(false);
    form->addRow(QString(), d_show_formula_check);

    d_frame->addToLayout(mainLay, gbSet);
    d_frame->initializeInput(g, t);

    QDialogButtonBox *btns =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(btns, &QDialogButtonBox::accepted, this, &IntegrationXDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, this, &IntegrationXDialog::reject);
    mainLay->addWidget(btns);

    connect(d_frame, &XFunctionDialogFrame::themeLoaded, this, &IntegrationXDialog::applySettings);
    connect(d_frame, &XFunctionDialogFrame::themeRequestedForSave, this,
            [this](QVariantMap &out) { out = currentSettings(); });
}

QVariantMap IntegrationXDialog::currentSettings() const
{
    QVariantMap m;
    d_frame->writeCommonTheme(m);
    m.insert(QStringLiteral("method"), d_method_combo->currentData().toInt());
    m.insert(QStringLiteral("showSummary"), d_show_formula_check->isChecked());
    return m;
}

void IntegrationXDialog::applySettings(const QVariantMap &s)
{
    d_frame->applyCommonTheme(s);
    if (s.contains(QStringLiteral("method"))) {
        const int idx = d_method_combo->findData(s.value(QStringLiteral("method")).toInt());
        if (idx >= 0)
            d_method_combo->setCurrentIndex(idx);
    }
    if (s.contains(QStringLiteral("showSummary")))
        d_show_formula_check->setChecked(s.value(QStringLiteral("showSummary")).toBool());
}

void IntegrationXDialog::accept()
{
    if (!d_app) {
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

    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("Integrate"), settings);
    const ScopedProjectUndoStep oneStep(d_app->project());
    const RecalcManager::RecalcMode rMode = d_frame->selectedRecalcMode();

    Graph *g = d_frame->graph();
    Table *srcTbl = d_frame->selectedTable();
    const bool plotCurve = d_frame->plotResultToGraph();
    const int method = d_method_combo->currentData().toInt();
    QScopedValueRollback<bool> logGuard(d_app->writeFitResultsToLog, d_frame->writeToLog());

    std::unique_ptr<Integration> integ;
    QString curveTitle;
    QStringList curvesBefore;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        integ.reset(new Integration(d_app, g, curveTitle, xFrom, xTo));
    } else if (srcTbl) {
        integ.reset(new Integration(d_app, static_cast<Graph *>(nullptr)));
        integ->setDataFromTable(srcTbl, d_frame->selectedXColumnName(),
                                d_frame->selectedYColumnName(), d_frame->selectedStartRow(),
                                d_frame->selectedEndRow(), xFrom, xTo);
    }
    if (!integ)
        return;

    integ->setMethod(static_cast<Integration::InterpolationMethod>(method));
    integ->setPlotResult(plotCurve && g != nullptr);
    if (integ->error() || !integ->run())
        return;

    Table *outSheet = nullptr;
    const auto outDest = d_frame->outputDestination();
    if (outDest != XFunctionDialogFrame::OutputNone) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl
                : nullptr;
        outSheet = RecalcManager::createWorkbookResultSheet(
                d_app, targetBookTbl, QStringLiteral("Integrate"), 4, 2,
                tr("Integration Result"), g == nullptr);
        if (outSheet) {
            outSheet->setColumnType(0, SciDAVis::ColumnMode::Text);
            outSheet->setColumnType(1, SciDAVis::ColumnMode::Numeric);
            outSheet->setColPlotDesignation(0, SciDAVis::X);
            outSheet->setColPlotDesignation(1, SciDAVis::Y);
            outSheet->column(0)->setLongName(tr("Quantity"));
            outSheet->column(1)->setLongName(tr("Value"));
            outSheet->column(0)->setTextAt(0, tr("Area"));
            outSheet->column(1)->setValueAt(0, integ->result());
            outSheet->column(0)->setTextAt(1, tr("From x"));
            outSheet->column(1)->setValueAt(1, integ->x().empty() ? xFrom : integ->x().front());
            outSheet->column(0)->setTextAt(2, tr("To x"));
            outSheet->column(1)->setValueAt(2, integ->x().empty() ? xTo : integ->x().back());
            outSheet->column(0)->setTextAt(3, tr("Points"));
            outSheet->column(1)->setValueAt(3, double(integ->dataSize()));
        }
    }

    Legend *mrk = nullptr;
    if (g && d_show_formula_check->isChecked()) {
        mrk = g->newLegend(QStringLiteral("%1 = %2").arg(
                tr("Area"), QLocale().toString(integ->result(), 'g', 6)));
        if (mrk)
            CurveMathTools::placeCalloutAutoAvoid(g, mrk, 14, false, true);
        g->replot();
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        linkParams.insert(QStringLiteral("method"), method);
        linkParams.insert(QStringLiteral("plotResult"), plotCurve);
        d_frame->writeRangeParams(linkParams, xFrom, xTo, g == nullptr);
        if (g && !curveTitle.isEmpty()) {
            const QStringList curvesAfter = g->curvesList();
            QString outCurveTitle;
            for (int i = curvesAfter.size() - 1; i >= 0; --i) {
                if (!curvesBefore.contains(curvesAfter[i])) {
                    outCurveTitle = curvesAfter[i];
                    break;
                }
            }
            const int linkId = RecalcManager::instance(d_app)->registerLink(
                    d_app, g, srcTbl, curveTitle, outCurveTitle, RecalcManager::OpIntegrate,
                    linkParams, outSheet, rMode);
            linkRegistered = (linkId > 0);
            RecalcManager::instance(d_app)->setLinkSummaryMarker(linkId, mrk);
        } else if (!g && outSheet) {
            const QString wsLabel = QStringLiteral("%1:%2")
                                            .arg(d_frame->selectedXColumnName(),
                                                 d_frame->selectedYColumnName());
            const int linkId = RecalcManager::instance(d_app)->registerLink(
                    d_app, nullptr, srcTbl, wsLabel, QString(), RecalcManager::OpIntegrate,
                    linkParams, outSheet, rMode);
            linkRegistered = (linkId > 0);
        }
    }
    if (!linkRegistered && srcTbl && outSheet) {
        RecalcManager::instance(d_app)->markStaticResultTable(srcTbl, outSheet, tr("Integrate"));
    }

    QDialog::accept();
}

// ============================================================================
// DifferentiationXDialog (A-10, A-11, A-39)
// ============================================================================

DifferentiationXDialog::DifferentiationXDialog(ApplicationWindow *app, Graph *g, Table *t,
                                               QWidget *parent)
    : QDialog(parent ? parent : app), d_app(app)
{
    setWindowTitle(tr("Differentiate"));
    setObjectName(QStringLiteral("DifferentiationXDialog"));
    setMinimumWidth(460);

    QVBoxLayout *mainLay = new QVBoxLayout(this);
    d_frame = new XFunctionDialogFrame(QStringLiteral("Differentiate"), app, this, true, true,
                                       g != nullptr);

    d_frame->addToLayout(mainLay, nullptr);
    d_frame->initializeInput(g, t);

    QDialogButtonBox *btns =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(btns, &QDialogButtonBox::accepted, this, &DifferentiationXDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, this, &DifferentiationXDialog::reject);
    mainLay->addWidget(btns);

    connect(d_frame, &XFunctionDialogFrame::themeLoaded, this,
            &DifferentiationXDialog::applySettings);
    connect(d_frame, &XFunctionDialogFrame::themeRequestedForSave, this,
            [this](QVariantMap &out) { out = currentSettings(); });
}

QVariantMap DifferentiationXDialog::currentSettings() const
{
    QVariantMap m;
    d_frame->writeCommonTheme(m);
    return m;
}

void DifferentiationXDialog::applySettings(const QVariantMap &s)
{
    d_frame->applyCommonTheme(s);
}

void DifferentiationXDialog::accept()
{
    if (!d_app) {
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

    const QVariantMap settings = currentSettings();
    RecalcManager::recordLastAnalysisTool(QStringLiteral("Differentiate"), settings);
    const ScopedProjectUndoStep oneStep(d_app->project());
    const RecalcManager::RecalcMode rMode = d_frame->selectedRecalcMode();

    Graph *g = d_frame->graph();
    Table *srcTbl = d_frame->selectedTable();
    const bool plotCurve = d_frame->plotResultToGraph();
    QScopedValueRollback<bool> logGuard(d_app->writeFitResultsToLog, d_frame->writeToLog());

    std::unique_ptr<Differentiation> diff;
    QString curveTitle;
    QStringList curvesBefore;
    if (g) {
        curveTitle = d_frame->selectedCurveName();
        if (curveTitle.isEmpty() && !g->analysableCurvesList().isEmpty())
            curveTitle = g->analysableCurvesList().first();
        curvesBefore = g->curvesList();
        diff.reset(new Differentiation(d_app, g, curveTitle, xFrom, xTo));
    } else if (srcTbl) {
        diff.reset(new Differentiation(d_app, static_cast<Graph *>(nullptr)));
        diff->setDataFromTable(srcTbl, d_frame->selectedXColumnName(),
                               d_frame->selectedYColumnName(), d_frame->selectedStartRow(),
                               d_frame->selectedEndRow(), xFrom, xTo);
    }
    if (!diff)
        return;

    diff->setPlotResult(plotCurve && g != nullptr);
    if (diff->error() || !diff->run())
        return;

    Table *outSheet = nullptr;
    const auto outDest = d_frame->outputDestination();
    if (outDest != XFunctionDialogFrame::OutputNone && !diff->lastOutputX().empty()) {
        Table *targetBookTbl = (outDest == XFunctionDialogFrame::OutputSourceWorkbookSheet)
                ? srcTbl
                : nullptr;
        const Column *srcX = srcTbl
                ? srcTbl->column(d_frame->selectedXColumnName())
                : nullptr;
        outSheet = RecalcManager::writeCurveResultSheet(
                d_app, targetBookTbl, QStringLiteral("Differentiate"), tr("Derivative"), srcX,
                tr("Derivative dY/dX"), QString(), diff->lastOutputX(), diff->lastOutputY(),
                g == nullptr);
    }

    bool linkRegistered = false;
    if (rMode != RecalcManager::Disabled && srcTbl) {
        QVariantMap linkParams;
        d_frame->writeRangeParams(linkParams, xFrom, xTo, g == nullptr);
        if (g && !curveTitle.isEmpty()) {
            const QStringList curvesAfter = g->curvesList();
            QString outCurveTitle;
            for (int i = curvesAfter.size() - 1; i >= 0; --i) {
                if (!curvesBefore.contains(curvesAfter[i])) {
                    outCurveTitle = curvesAfter[i];
                    break;
                }
            }
            // The derivative graph made by Differentiation::output() is redrawn from its
            // hidden table, which the link rewrites on every recalculation (N1-03).
            const int linkId = RecalcManager::instance(d_app)->registerLink(
                    d_app, g, srcTbl, curveTitle, outCurveTitle, RecalcManager::OpDifferentiate,
                    linkParams, outSheet, rMode, diff->lastPlotTable());
            linkRegistered = (linkId > 0);
        } else if (!g && outSheet) {
            const QString wsLabel = QStringLiteral("%1:%2")
                                            .arg(d_frame->selectedXColumnName(),
                                                 d_frame->selectedYColumnName());
            const int linkId = RecalcManager::instance(d_app)->registerLink(
                    d_app, nullptr, srcTbl, wsLabel, QString(), RecalcManager::OpDifferentiate,
                    linkParams, outSheet, rMode);
            linkRegistered = (linkId > 0);
        }
    }
    if (!linkRegistered && srcTbl && outSheet)
        RecalcManager::instance(d_app)->markStaticResultTable(srcTbl, outSheet, tr("Differentiate"));

    QDialog::accept();
}
