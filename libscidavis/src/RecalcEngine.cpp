/***************************************************************************
    File                 : RecalcEngine.cpp
    Project              : ToriGraph (SciDAVis OriginPro 2021 Parity)
    Description          : OriginPro Dynamic Recalculation Engine ("Green Lock"),
                           Batch Repeat for All Curves, and Dialog Theme Manager
 ***************************************************************************/
#include "RecalcEngine.h"

#include "AdvancedSignalProc.h"
#include "ApplicationWindow.h"
#include "CurveMathTools.h"
#include "Differentiation.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "I18nJapanese.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "MultiPeakFit.h"
#include "NonLinearFit.h"
#include "PiecewiseAndRobustFit.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "PolynomialFit.h"
#include "SmoothFilter.h"
#include "Table.h"
#include "core/Project.h"
#include "core/column/Column.h"

#include <qwt_plot_canvas.h>
#include <qwt_plot_curve.h>

#include <QApplication>
#include <QByteArray>
#include <QComboBox>
#include <QDataStream>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHash>
#include <QIODevice>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSet>
#include <QSettings>
#include <QStatusBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>
#include <vector>

namespace {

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
    const QString cand = mapper(title);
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
        double vx = src->x(i);
        double vy = src->y(i);
        if (std::isfinite(vx) && std::isfinite(vy)) {
            xs.push_back(vx);
            ys.push_back(vy);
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
    g->insertPlotItem(dc, Graph::Line);
    g->updatePlot();
    return dc;
}

void updateFitSummaryTable(Table *resultTable, const QStringList &names,
                           const std::vector<double> &vals, const std::vector<double> &errs,
                           double r2)
{
    if (!resultTable || vals.empty())
        return;
    const int p = static_cast<int>(vals.size());
    if (resultTable->numRows() < p)
        resultTable->setNumRows(p);
    if (resultTable->numCols() < 2)
        resultTable->setNumCols(3);

    for (int i = 0; i < p; ++i) {
        if (i < names.size() && resultTable->column(0)) {
            if (resultTable->column(0)->columnMode() == SciDAVis::ColumnMode::Text)
                resultTable->column(0)->setTextAt(i, names[i]);
        }
        if (resultTable->column(1)
            && resultTable->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric) {
            resultTable->column(1)->setValueAt(i, vals[static_cast<size_t>(i)]);
        }
        if (resultTable->numCols() >= 3 && resultTable->column(2)
            && resultTable->column(2)->columnMode() == SciDAVis::ColumnMode::Numeric
            && i < static_cast<int>(errs.size())) {
            resultTable->column(2)->setValueAt(i, errs[static_cast<size_t>(i)]);
        }
    }
    if (resultTable->numRows() > p && resultTable->column(1)
        && resultTable->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric) {
        if (resultTable->column(0)
            && resultTable->column(0)->columnMode() == SciDAVis::ColumnMode::Text) {
            QString lbl = resultTable->column(0)->textAt(p);
            if (lbl.contains(QStringLiteral("R^2"), Qt::CaseInsensitive) || lbl.isEmpty()) {
                resultTable->column(0)->setTextAt(p, QStringLiteral("R^2"));
                resultTable->column(1)->setValueAt(p, r2);
            }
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
        if (d_mode == Auto && !Table::isUndoRedoReplaying())
            recalculateAll();
    }
}

void RecalcManager::pruneDeadLinks()
{
    for (int i = d_links.size() - 1; i >= 0; --i) {
        if (d_links[i].graph.isNull() || d_links[i].srcTable.isNull()
            || (d_links[i].app.isNull() && d_app.isNull())) {
            d_links.removeAt(i);
        }
    }
}

void RecalcManager::setRecalcMode(RecalcMode mode)
{
    d_mode = mode;
    pruneDeadLinks();

    if (d_mode == Auto && hasDirtyLinks())
        recalculateAll();

    QList<Graph *> graphs;
    for (const RecalcLink &lnk : d_links) {
        if (lnk.graph && !graphs.contains(lnk.graph.data()))
            graphs.append(lnk.graph.data());
    }
    for (Graph *g : graphs)
        updateLockBadge(g);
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
            dst.srcCurveTitle = copy.srcCurveTitle;
            dst.outCurveTitle = copy.outCurveTitle;
            dst.extraCurveTitles = copy.extraCurveTitles;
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
        if (lnk.graph.isNull() || lnk.srcTable.isNull())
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

void RecalcManager::connectLinkSources(Graph *g, Table *srcTable)
{
    if (srcTable)
        connect(srcTable, &Table::modifiedData, this, &RecalcManager::onTableDataModified,
                Qt::UniqueConnection);
    if (g)
        connect(g, &QObject::destroyed, this, &RecalcManager::onGraphDestroyed,
                Qt::UniqueConnection);
}

int RecalcManager::registerLink(ApplicationWindow *app, Graph *g, Table *srcTable,
                                const QString &srcCurveTitle, const QString &outCurveTitle,
                                OpType op, const QVariantMap &params, Table *resultTable)
{
    ApplicationWindow *effApp = app ? app : d_app.data();
    if (effApp)
        d_app = effApp;
    if (!effApp || !g)
        return -1;

    // Never reallocate or prune d_links re-entrantly while executeLink is running
    if (d_recalculating) {
        const QString resolvedSrc = resolveCurveForRegistration(g, srcCurveTitle);
        for (RecalcLink &existing : d_links) {
            if (existing.graph == g && existing.op == op
                && (existing.srcCurveTitle == resolvedSrc || existing.srcTable == srcTable)) {
                if (!outCurveTitle.isEmpty())
                    existing.outCurveTitle = outCurveTitle;
                if (resultTable)
                    existing.resultTable = resultTable;
                return existing.id;
            }
        }
        return 0;
    }

    pruneDeadLinks();

    // A source curve that cannot be found is an error; never fall back to another curve.
    QString resolvedSrc = resolveCurveForRegistration(g, srcCurveTitle);
    if (resolvedSrc.isEmpty())
        return -1;
    Table *effSrcTable = srcTable;
    if (!effSrcTable) {
        if (auto *dc = dynamic_cast<DataCurve *>(g->curve(resolvedSrc)))
            effSrcTable = dc->table();
    }
    if (!effSrcTable)
        return -1;

    const QString effOut = outCurveTitle;

    connectLinkSources(g, effSrcTable);

    QPointer<Graph> gGuard(g);

    // Update in place if an identical link already exists
    for (int i = 0; i < d_links.size(); ++i) {
        RecalcLink &existing = d_links[i];
        if (existing.graph == g && existing.srcTable == effSrcTable
            && existing.srcCurveTitle == resolvedSrc && existing.op == op
            && (effOut.isEmpty() || existing.outCurveTitle == effOut
                || existing.desiredOutTitle == outCurveTitle)) {
            const int existingId = existing.id;
            existing.app = effApp;
            existing.params = params;
            existing.resultTable = resultTable;
            if (!outCurveTitle.isEmpty())
                existing.desiredOutTitle = outCurveTitle;
            if (!effOut.isEmpty())
                existing.outCurveTitle = effOut;
            const bool needExec = (d_mode == Auto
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
    link.resultTable = resultTable;
    link.dirty = false;

    const int newId = link.id;
    const bool needExec =
            (d_mode == Auto && (link.outCurveTitle.isEmpty() || g->curve(link.outCurveTitle) == nullptr));
    d_links.append(link);
    connect(g, &QObject::destroyed, this, [this, newId]() {
        const int idx = findLinkIndexById(newId);
        if (idx >= 0)
            d_links.removeAt(idx);
    });

    // If caller registered a live link before running the operation, materialize the output curve immediately in Auto mode
    if (needExec)
        executeLinkById(newId);

    if (gGuard)
        updateLockBadge(gGuard.data());
    return newId;
}

void RecalcManager::setLinkSummaryMarkerId(int linkId, long markerId)
{
    const int idx = findLinkIndexById(linkId);
    if (idx >= 0)
        d_links[idx].summaryMarkerId = markerId;
}

void RecalcManager::removeLinksForGraph(Graph *g)
{
    if (!g)
        return;
    for (int i = d_links.size() - 1; i >= 0; --i) {
        if (d_links[i].graph == g || d_links[i].graph.isNull())
            d_links.removeAt(i);
    }
    updateLockBadge(g);
}

int RecalcManager::activeLinkCount(Graph *g) const
{
    int count = 0;
    for (const RecalcLink &lnk : d_links) {
        if (lnk.graph.isNull() || lnk.srcTable.isNull())
            continue;
        if (!g || lnk.graph == g)
            ++count;
    }
    return count;
}

bool RecalcManager::hasDirtyLinks(Graph *g) const
{
    for (const RecalcLink &lnk : d_links) {
        if (lnk.graph.isNull() || lnk.srcTable.isNull() || (lnk.app.isNull() && d_app.isNull()))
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
    int updated = 0;
    QVector<QPointer<Graph>> touchedGraphs;
    QPointer<Graph> filterGuard(filterGraph);

    QVector<int> linkIds;
    linkIds.reserve(d_links.size());
    for (const RecalcLink &lnk : d_links) {
        if (!lnk.graph || !lnk.srcTable || (!lnk.app && !d_app))
            continue;
        if (filterGraph && lnk.graph != filterGraph)
            continue;
        linkIds.append(lnk.id);
    }

    for (int id : linkIds) {
        const int idx = findLinkIndexById(id);
        if (idx < 0 || !d_links[idx].graph || !d_links[idx].srcTable
            || (!d_links[idx].app && !d_app)) {
            continue;
        }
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

void RecalcManager::onTableDataModified(Table *t, const QString &colName)
{
    if (d_recalculating || d_mode == Disabled || !t)
        return;

    pruneDeadLinks();

    QVector<int> queue;
    QSet<int> queuedIds;
    auto enqueueForTable = [&](Table *srcTbl) {
        if (!srcTbl)
            return;
        for (const RecalcLink &lnk : d_links) {
            if (lnk.srcTable != srcTbl || lnk.graph.isNull() || lnk.resultTable == srcTbl)
                continue;
            if (!queuedIds.contains(lnk.id)) {
                queuedIds.insert(lnk.id);
                queue.append(lnk.id);
            }
        }
    };
    enqueueForTable(t);

    const bool undoReplay = Table::isUndoRedoReplaying();
    QVector<QPointer<Graph>> touchedGraphs;
    for (int qi = 0; qi < queue.size(); ++qi) {
        const int id = queue[qi];
        const int idx = findLinkIndexById(id);
        if (idx < 0 || d_links[idx].srcTable.isNull() || d_links[idx].graph.isNull()
            || d_links[idx].resultTable == d_links[idx].srcTable)
            continue;

        QPointer<Graph> g = d_links[idx].graph;
        if (d_links[idx].srcTable == t && !colName.isEmpty() && g)
            g->updateCurvesData(t, colName);

        const int curIdx = findLinkIndexById(id);
        if (curIdx < 0 || !g)
            continue;

        if (undoReplay || d_mode == Manual || d_defer_auto_depth > 0) {
            // Never push commands onto d_project->undoStack() while an Undo/Redo replay runs,
            // and coalesce Auto recalculations while deferred.
            d_links[curIdx].dirty = true;
            if (d_defer_auto_depth > 0)
                d_has_deferred_dirty = true;
            if (!touchedGraphs.contains(g))
                touchedGraphs.append(g);
            // Also mark downstream chained links dirty (cycle-guarded by queuedIds).
            if (Table *resTbl = d_links[curIdx].resultTable.data())
                enqueueForTable(resTbl);
            if (QwtPlotCurve *oc = g->curve(d_links[curIdx].outCurveTitle)) {
                if (auto *dc = dynamic_cast<DataCurve *>(oc))
                    enqueueForTable(dc->table());
            }
        } else if (d_mode == Auto) {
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
    for (int i = d_links.size() - 1; i >= 0; --i) {
        if (d_links[i].graph.isNull())
            d_links.removeAt(i);
    }
}

bool RecalcManager::executeLink(RecalcLink &link)
{
    if (d_recalculating || Table::isUndoRedoReplaying())
        return false;

    ApplicationWindow *app = link.app ? link.app.data() : d_app.data();
    Graph *g = link.graph.data();
    Table *srcTbl = link.srcTable.data();
    if (!app || !g || !srcTbl) {
        link.lastError = tr("The graph or the source table of the link no longer exists.");
        return false;
    }

    QScopedValueRollback<bool> recalcGuard(d_recalculating, true);
    ScopedProjectUndoSuppressor undoSuppress(app->project());
    ScopedMultiLayerUndoSuppressor mlUndoSuppress(g->multiLayerParent());
    QScopedValueRollback<bool> logGuard(app->writeFitResultsToLog, false);
    QScopedValueRollback<bool> pasteGuard(app->pasteFitResultsToPlot, false);

    // Refresh all DataCurves on g backed by srcTbl so Fit/Filter sees up-to-date X/Y values
    for (int c = 0; c < srcTbl->numCols(); ++c)
        g->updateCurvesData(srcTbl, srcTbl->colName(c));

    // Strict lookup: if the source curve is gone (removed or renamed) the link must not be
    // re-bound to some other curve. Leave the old output alone and report the problem.
    const QString srcCurve = resolveGraphCurveTitle(g, link.srcCurveTitle);
    if (srcCurve.isEmpty() || !g->curve(srcCurve)) {
        link.lastError =
                tr("Source curve \"%1\" was not found on the graph.").arg(link.srcCurveTitle);
        return false;
    }
    link.srcCurveTitle = srcCurve;

    // The previous output (curves and hidden tables) stays on the graph until the new
    // fit/filter result exists. Curves are tracked by pointer because the new output may get the
    // same title as the old one.
    QList<QwtPlotCurve *> beforePtrs;
    for (int i = 0; i < g->curves(); ++i) {
        if (QwtPlotCurve *c = g->curve(i))
            beforePtrs.append(c);
    }
    QwtPlotCurve *srcCurvePtr = g->curve(srcCurve);

    const QString oldOutTitle = link.outCurveTitle;
    QwtPlotCurve *oldOutCurve = oldOutTitle.isEmpty() ? nullptr : g->curve(oldOutTitle);
    if (oldOutCurve == srcCurvePtr)
        oldOutCurve = nullptr; // never delete the source
    bool hasSavedPen = false;
    QPen savedPen;
    QString oldLegendLabel;
    if (oldOutCurve) {
        savedPen = oldOutCurve->pen();
        hasSavedPen = true;
        if (Legend *leg = g->legend()) {
            const int oldIdx = indexOfCurvePtr(g, oldOutCurve);
            if (oldIdx >= 0) {
                const QString nStr = QString::number(oldIdx + 1);
                const QStringList legLines = leg->text().split(QLatin1Char('\n'));
                for (const QString &ln : legLines) {
                    const QString cPfx = QStringLiteral("\\c{%1}").arg(nStr);
                    const QString pPfx = QStringLiteral("\\p{%1}").arg(nStr);
                    const QString lPfx = QStringLiteral("\\l(%1)").arg(nStr);
                    if (ln.startsWith(cPfx)) {
                        oldLegendLabel = ln.mid(cPfx.length());
                        break;
                    }
                    if (ln.startsWith(pPfx)) {
                        oldLegendLabel = ln.mid(pPfx.length());
                        break;
                    }
                    if (ln.startsWith(lPfx)) {
                        oldLegendLabel = ln.mid(lPfx.length());
                        break;
                    }
                }
            }
        }
    }
    QList<QwtPlotCurve *> oldExtraCurves;
    for (const QString &extraTitle : link.extraCurveTitles) {
        QwtPlotCurve *ec = extraTitle.isEmpty() ? nullptr : g->curve(extraTitle);
        if (ec && ec != srcCurvePtr && ec != oldOutCurve && !oldExtraCurves.contains(ec))
            oldExtraCurves.append(ec);
    }

    QStringList fitParamNames;
    std::vector<double> fitVals;
    std::vector<double> fitErrs;
    double fitR2 = 0.0;
    QString summaryBoxText;

    QString errMsg = tr("The fit/filter could not be computed for curve \"%1\" "
                        "(not enough valid data or invalid settings).")
                             .arg(srcCurve);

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

    switch (link.op) {
    case OpLinearFit: {
        LinearFit fitter(app, g, srcCurve);
        fitter.setSilent(true);
        if (fitter.error())
            return false;
        int pts = link.params.value(QStringLiteral("points"),
                                    app->d_2_linear_fit_points ? 2 : std::max(2, app->fitPoints))
                          .toInt();
        bool genFn = link.params.value(QStringLiteral("generateFunction"), true).toBool();
        fitter.scaleErrors(app->fit_scale_errors);
        fitter.setOutputPrecision(app->fit_output_precision);
        fitter.generateFunction(genFn, std::max(2, pts));
        fitter.fit();
        fitParamNames = QStringList{ QStringLiteral("B"), QStringLiteral("A") };
        fitVals = fitter.results();
        fitErrs = fitter.errors();
        fitR2 = fitter.rSquare();
        summaryBoxText = fitter.formatFitSummaryBoxText();
        break;
    }
    case OpPolyFit: {
        int order = std::max(1, link.params.value(QStringLiteral("order"), 2).toInt());
        QString cTitle = srcCurve;
        PolynomialFit fitter(app, g, cTitle, order, false);
        fitter.setSilent(true);
        if (fitter.error())
            return false;
        int pts = std::max(2, link.params.value(QStringLiteral("points"), app->fitPoints).toInt());
        bool genFn = link.params.value(QStringLiteral("generateFunction"), true).toBool();
        fitter.scaleErrors(app->fit_scale_errors);
        fitter.setOutputPrecision(app->fit_output_precision);
        fitter.generateFunction(genFn, pts);
        fitter.fit();
        fitParamNames = PolynomialFit::generateParameterList(order);
        fitVals = fitter.results();
        fitErrs = fitter.errors();
        fitR2 = fitter.rSquare();
        summaryBoxText = fitter.formatFitSummaryBoxText();
        break;
    }
    case OpNonLinearBuiltIn: {
        NonLinearFit fitter(app, g, srcCurve);
        fitter.setSilent(true);
        if (fitter.error())
            return false;
        QString modelName =
                link.params.value(QStringLiteral("model"), QStringLiteral("GaussAmp")).toString();
        QStringList resolvedParamNames;
        if (fitter.setBuiltInModel(modelName)) {
            resolvedParamNames = NonLinearFit::builtInModelParameters(modelName);
        } else {
            QString formula = link.params.value(QStringLiteral("formula")).toString();
            QStringList pList = link.params.value(QStringLiteral("paramNames")).toStringList();
            if (!formula.isEmpty() && !pList.isEmpty()) {
                fitter.setParametersList(pList);
                fitter.setFormula(formula);
                resolvedParamNames = pList;
            } else {
                fitter.setBuiltInModel(QStringLiteral("GaussAmp"));
                resolvedParamNames =
                        NonLinearFit::builtInModelParameters(QStringLiteral("GaussAmp"));
            }
        }
        fitter.guessInitialValues();
        fitter.scaleErrors(app->fit_scale_errors);
        fitter.setOutputPrecision(app->fit_output_precision);
        int pts = std::max(20, link.params.value(QStringLiteral("points"), app->fitPoints).toInt());
        fitter.generateFunction(link.params.value(QStringLiteral("generateFunction"), true).toBool(),
                                pts);
        fitter.fit();
        fitParamNames = resolvedParamNames;
        fitVals = fitter.results();
        fitErrs = fitter.errors();
        fitR2 = fitter.rSquare();
        summaryBoxText = fitter.formatFitSummaryBoxText();
        break;
    }
    case OpMultiPeakFit: {
        int profile = link.params.value(QStringLiteral("profile"), int(MultiPeakFit::Gauss)).toInt();
        int peaks = std::max(1, link.params.value(QStringLiteral("peaks"), 2).toInt());
        MultiPeakFit fitter(app, g, static_cast<MultiPeakFit::PeakProfile>(profile), peaks);
        fitter.setSilent(true);
        fitter.enablePeakCurves(link.params.value(QStringLiteral("peakCurves"), false).toBool());
        if (!fitter.setDataFromCurve(srcCurve))
            return false;
        double prom = link.params.value(QStringLiteral("prominence"), 0.08).toDouble();
        fitter.autoDetectPeaks(peaks, prom);
        fitter.scaleErrors(app->fit_scale_errors);
        fitter.setOutputPrecision(app->fit_output_precision);
        fitter.generateFunction(true,
                                std::max(50, link.params.value(QStringLiteral("points"), 200).toInt()));
        fitter.fit();
        fitParamNames = MultiPeakFit::generateParameterList(peaks);
        fitVals = fitter.results();
        fitErrs = fitter.errors();
        fitR2 = fitter.rSquare();
        summaryBoxText = fitter.formatFitSummaryBoxText();
        break;
    }
    case OpSmooth: {
        int method = link.params
                             .value(QStringLiteral("method"), int(SmoothFilter::SavitzkyGolay))
                             .toInt();
        SmoothFilter sf(app, g, srcCurve, method);
        sf.setSilent(true);
        if (sf.error())
            return false;
        int pts = std::max(3, link.params.value(QStringLiteral("points"), 5).toInt());
        if (method == int(SmoothFilter::SavitzkyGolay)) {
            int rightPts = link.params.contains(QStringLiteral("rightPoints"))
                    ? std::max(1, link.params.value(QStringLiteral("rightPoints")).toInt())
                    : std::max(1, pts / 2);
            int leftPts = link.params.contains(QStringLiteral("leftPoints"))
                    ? std::max(1, link.params.value(QStringLiteral("leftPoints")).toInt())
                    : rightPts;
            sf.setSmoothPoints(rightPts, leftPts);
            const int maxOrder = std::max(1, leftPts + rightPts - 1);
            sf.setPolynomOrder(
                    std::clamp(link.params.value(QStringLiteral("polyOrder"), 2).toInt(), 1, maxOrder));
        } else {
            sf.setSmoothPoints(pts, 0);
        }
        sf.run();
        break;
    }
    case OpNormalize: {
        if (!createNormalizedCurveOnGraph(app, g, srcCurve, link.params))
            return false;
        break;
    }
    case OpDifferentiate: {
        Differentiation diff(app, g, srcCurve);
        diff.setSilent(true);
        if (diff.error())
            return false;
        diff.run();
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
            if (!link.resultTable) {
                link.resultTable = res.reportTable;
            } else if (res.reportTable != link.resultTable.data()) {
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
            if (!link.resultTable) {
                link.resultTable = res.reportTable;
            } else if (res.reportTable != link.resultTable.data()) {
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
                    zeroPhase, rippleDb)) {
            return false;
        }
        break;
    }
    case OpSavGolDeriv: {
        int derivOrder = std::clamp(link.params.value(QStringLiteral("derivOrder"), 1).toInt(), 1, 4);
        int windowPoints = std::max(3, link.params.value(QStringLiteral("windowPoints"), 9).toInt());
        int polyOrder = std::max(1, link.params.value(QStringLiteral("polyOrder"), 3).toInt());
        if (!AdvancedSignalProc::savitzkyGolayDerivative(app, g, srcCurve, derivOrder, windowPoints,
                                                         polyOrder)) {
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
                    soft, scale)) {
            return false;
        }
        break;
    }
    }
    return true;
    };

    const bool opOk = runOp();

    // Curves created by this run (pointer diff, in graph order).
    QList<QwtPlotCurve *> addedCurves;
    for (int i = 0; i < g->curves(); ++i) {
        QwtPlotCurve *c = g->curve(i);
        if (c && !beforePtrs.contains(c))
            addedCurves.append(c);
    }

    // True if any curve on any graph in the project (other than `ignore`) or another link uses table t.
    auto tableStillUsed = [&](Table *t, const QList<QwtPlotCurve *> &ignore) -> bool {
        if (!t)
            return false;
        for (const RecalcLink &other : d_links) {
            if (other.id == link.id)
                continue;
            if (other.srcTable == t || other.resultTable == t)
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

    // Removes a curve of the graph by pointer and closes its hidden table if nothing else uses
    // it. protectedTables are never closed (tables of the new output).
    auto retireCurve = [&](QwtPlotCurve *c, const QList<Table *> &protectedTables,
                           bool autoSignalTable) {
        const int idx = indexOfCurvePtr(g, c);
        if (idx < 0)
            return; // already gone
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

    QList<Table *> newTables;
    for (QwtPlotCurve *c : addedCurves) {
        if (auto *dc = dynamic_cast<DataCurve *>(c)) {
            if (dc->table() && !newTables.contains(dc->table()))
                newTables.append(dc->table());
        }
    }

    if (!opOk || addedCurves.isEmpty()) {
        // Failure: discard whatever the failed run left behind and keep the old output intact.
        for (int k = addedCurves.size() - 1; k >= 0; --k)
            retireCurve(addedCurves[k], QList<Table *>(), false);
        link.lastError = opOk ? tr("The operation produced no output curve for \"%1\".")
                                        .arg(srcCurve)
                              : errMsg;
        g->replot();
        return false;
    }

    // Success: rebind any downstream chained links referencing the replaced output curve/table
    // before retiring the old curve so chains (e.g., Smooth -> Fit) stay connected.
    Table *oldOutTable = nullptr;
    if (auto *oldDc = dynamic_cast<DataCurve *>(oldOutCurve))
        oldOutTable = oldDc->table();

    QwtPlotCurve *newPrimary = addedCurves.first();
    Table *newOutTable = nullptr;
    if (auto *newDc = dynamic_cast<DataCurve *>(newPrimary))
        newOutTable = newDc->table();

    QString primaryTitle = newPrimary->title().text();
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
            auto *holder = dynamic_cast<QwtPlotCurve *>(it);
            if (holder && (holder == oldOutCurve || oldExtraCurves.contains(holder))
                && !addedCurves.contains(holder))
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
    if (hasSavedPen)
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

    const bool isAutoSignalTable = (link.op == OpIIRFilter || link.op == OpSavGolDeriv
                                    || link.op == OpWaveletDenoise);
    for (QwtPlotCurve *ec : oldExtraCurves) {
        if (!addedCurves.contains(ec))
            retireCurve(ec, newTables, false);
    }
    if (oldOutCurve && !addedCurves.contains(oldOutCurve))
        retireCurve(oldOutCurve, newTables, isAutoSignalTable);

    link.outCurveTitle = primaryTitle;
    link.extraCurveTitles.clear();
    for (int k = 1; k < addedCurves.size(); ++k)
        link.extraCurveTitles.append(addedCurves[k]->title().text());
    link.lastError.clear();

    const QString targetLegendLabel =
            !oldLegendLabel.isEmpty() ? oldLegendLabel : preferredTitle;
    if (!targetLegendLabel.isEmpty()) {
        if (Legend *leg = g->legend()) {
            const int finalIdx = indexOfCurvePtr(g, newPrimary);
            if (finalIdx >= 0) {
                const QString nStr = QString::number(finalIdx + 1);
                const QString txt = leg->text();
                const bool trailingNl = txt.endsWith(QLatin1Char('\n'));
                const QString core = trailingNl ? txt.chopped(1) : txt;
                QStringList legLines = core.split(QLatin1Char('\n'));
                bool changed = false;
                for (QString &ln : legLines) {
                    const QString cPfx = QStringLiteral("\\c{%1}").arg(nStr);
                    const QString pPfx = QStringLiteral("\\p{%1}").arg(nStr);
                    const QString lPfx = QStringLiteral("\\l(%1)").arg(nStr);
                    QString pfx;
                    if (ln.startsWith(cPfx))
                        pfx = cPfx;
                    else if (ln.startsWith(pPfx))
                        pfx = pPfx;
                    else if (ln.startsWith(lPfx))
                        pfx = lPfx;
                    if (!pfx.isEmpty()) {
                        const QString rep = pfx + targetLegendLabel;
                        if (ln != rep) {
                            ln = rep;
                            changed = true;
                        }
                        break;
                    }
                }
                if (changed) {
                    QString updated = legLines.join(QLatin1Char('\n'));
                    if (trailingNl)
                        updated.append(QLatin1Char('\n'));
                    leg->setText(updated);
                }
            }
        }
    }

    if (link.summaryMarkerId >= 0 && !summaryBoxText.isEmpty()
        && g->textMarkerKeys().contains(link.summaryMarkerId) && g->plotWidget()) {
        if (Legend *sumMrk = dynamic_cast<Legend *>(g->plotWidget()->marker(link.summaryMarkerId)))
            sumMrk->setText(summaryBoxText);
    }

    if (link.resultTable && !fitVals.empty())
        updateFitSummaryTable(link.resultTable.data(), fitParamNames, fitVals, fitErrs, fitR2);

    g->replot();
    return true;
}

void RecalcManager::updateLockBadge(Graph *g)
{
    if (!g || !g->plotWidget() || !g->plotWidget()->canvas())
        return;

    QWidget *canvas = g->plotWidget()->canvas();
    auto *badge = canvas->findChild<QPushButton *>(QStringLiteral("ToriGraphRecalcLockBadge"),
                                                   Qt::FindDirectChildrenOnly);

    const int nActive = activeLinkCount(g);
    if (nActive <= 0 || d_mode == Disabled) {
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
        QPointer<Graph> safeG(g);
        QObject::connect(badge, &QPushButton::clicked, this, [this, safeG]() {
            if (!safeG)
                return;
            Graph *grp = safeG.data();
            if (hasDirtyLinks(grp) && lastError(grp).isEmpty()) {
                recalculateAll(grp);
                return;
            }
            QPointer<RecalcManager> self(this);
            QPointer<QMenu> menu = new QMenu(grp);
            QAction *actNow = menu->addAction(QObject::tr("Recalculate Layer Now"));
            menu->addSeparator();
            QAction *actAuto = menu->addAction(QObject::tr("Auto Recalculate (Green Lock)"));
            actAuto->setCheckable(true);
            actAuto->setChecked(d_mode == Auto);
            QAction *actManual = menu->addAction(QObject::tr("Manual Recalculate"));
            actManual->setCheckable(true);
            actManual->setChecked(d_mode == Manual);
            QAction *actDisable = menu->addAction(QObject::tr("Disable Recalculation"));
            actDisable->setCheckable(true);
            actDisable->setChecked(d_mode == Disabled);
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
            else if (actionId == 2)
                setRecalcMode(Auto);
            else if (actionId == 3)
                setRecalcMode(Manual);
            else if (actionId == 4)
                setRecalcMode(Disabled);
            else if (actionId == 5)
                removeLinksForGraph(safeG.data());
        });
    }

    const bool dirty = hasDirtyLinks(g);
    QString text;
    QString style;
    QString state;

    const QString errText = lastError(g);

    if (!errText.isEmpty()) {
        text = QStringLiteral("[Recalc Error !]");
        state = QStringLiteral("Error");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(190, 40, 40, 235); color: #ffffff; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #701818; "
                "border-radius: 4px; padding: 2px 6px; }");
    } else if (dirty) {
        text = QStringLiteral("[Recalc Pending !]");
        state = QStringLiteral("Pending");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(230, 175, 25, 235); color: #181818; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #8a6400; "
                "border-radius: 4px; padding: 2px 6px; }");
    } else if (d_mode == Auto) {
        text = QStringLiteral("[Auto \xE2\x9C\x93]");
        state = QStringLiteral("Auto");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(34, 139, 34, 225); color: #ffffff; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #145a14; "
                "border-radius: 4px; padding: 2px 6px; }");
    } else {
        text = QStringLiteral("[Manual \xE2\x9C\x93]");
        state = QStringLiteral("Manual");
        style = QStringLiteral(
                "QPushButton { background-color: rgba(65, 105, 155, 220); color: #ffffff; "
                "font-weight: bold; font-size: 9pt; border: 1px solid #2b4a70; "
                "border-radius: 4px; padding: 2px 6px; }");
    }

    badge->setText(text);
    badge->setToolTip(errText.isEmpty()
                              ? QObject::tr("Dynamic Recalculation (%1 active link(s))").arg(nActive)
                              : QObject::tr("Dynamic Recalculation (%1 active link(s))\n%2")
                                        .arg(nActive)
                                        .arg(errText));
    badge->setStyleSheet(style);
    badge->adjustSize();
    badge->move(8, 8);
    badge->show();
    badge->raise();

    g->setProperty("recalcLockBadgeText", text);
    g->setProperty("recalcLockState", state);
}

// ----------------------------------------------------------------------------
// Persistence (.sciprj) and rename tracking
// ----------------------------------------------------------------------------

QString RecalcManager::saveLinksXmlForGraph(const Graph *g) const
{
    if (!g)
        return QString();

    QString out;
    QXmlStreamWriter w(&out);
    w.setAutoFormatting(false);
    bool any = false;
    w.writeStartElement(QStringLiteral("RecalcLinks"));
    w.writeAttribute(QStringLiteral("version"), QStringLiteral("1"));
    for (const RecalcLink &lnk : d_links) {
        if (lnk.graph.data() != g || lnk.srcTable.isNull())
            continue;
        any = true;
        w.writeStartElement(QStringLiteral("Link"));
        w.writeAttribute(QStringLiteral("op"), QString::number(static_cast<int>(lnk.op)));
        w.writeAttribute(QStringLiteral("srcTable"), lnk.srcTable->name());
        w.writeAttribute(QStringLiteral("srcCurve"), lnk.srcCurveTitle);
        w.writeAttribute(QStringLiteral("outCurve"), lnk.outCurveTitle);
        w.writeAttribute(QStringLiteral("desiredOut"), lnk.desiredOutTitle);
        w.writeAttribute(QStringLiteral("resultTable"),
                         lnk.resultTable ? lnk.resultTable->name() : QString());
        w.writeAttribute(QStringLiteral("dirty"), lnk.dirty ? QStringLiteral("1")
                                                            : QStringLiteral("0"));
        const int smIdx =
                (lnk.summaryMarkerId >= 0)
                        ? const_cast<Graph *>(g)->textMarkerKeys().indexOf(lnk.summaryMarkerId)
                        : -1;
        if (smIdx >= 0)
            w.writeAttribute(QStringLiteral("summaryMarkerIndex"), QString::number(smIdx));
        for (const QString &extra : lnk.extraCurveTitles)
            w.writeTextElement(QStringLiteral("Extra"), extra);
        const QByteArray json = QJsonDocument::fromVariant(QVariant(lnk.params))
                                        .toJson(QJsonDocument::Compact);
        w.writeTextElement(QStringLiteral("Params"), QString::fromUtf8(json));
        w.writeEndElement(); // Link
    }
    w.writeEndElement(); // RecalcLinks
    return any ? out : QString();
}

void RecalcManager::restoreLinkXmlForGraph(ApplicationWindow *app, Graph *g, const QString &xml)
{
    if (d_recalculating)
        return;
    ApplicationWindow *effApp = app ? app : d_app.data();
    if (effApp && d_app.isNull())
        d_app = effApp;
    if (!effApp || !g || xml.trimmed().isEmpty())
        return;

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
        link.srcCurveTitle = a.value(QLatin1String("srcCurve")).toString();
        link.outCurveTitle = a.value(QLatin1String("outCurve")).toString();
        link.desiredOutTitle = a.value(QLatin1String("desiredOut")).toString();
        link.dirty = (a.value(QLatin1String("dirty")).toString() == QLatin1String("1"));
        const QString smIdxStr = a.value(QLatin1String("summaryMarkerIndex")).toString();
        bool smOk = false;
        const int smIdx = smIdxStr.isEmpty() ? -1 : smIdxStr.toInt(&smOk);
        const QVector<int> textKeys = g->textMarkerKeys();
        if (smOk && smIdx >= 0 && smIdx < textKeys.size())
            link.summaryMarkerId = textKeys.at(smIdx);
        const QString srcTblName = a.value(QLatin1String("srcTable")).toString();
        const QString resTblName = a.value(QLatin1String("resultTable")).toString();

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

        if (!opOk || opInt < int(OpLinearFit) || opInt > int(OpWaveletDenoise))
            continue;

        Table *src = srcTblName.isEmpty() ? nullptr : effApp->table(srcTblName);
        if (!src) {
            if (auto *dc = dynamic_cast<DataCurve *>(g->curve(link.srcCurveTitle)))
                src = dc->table();
        }
        if (!src)
            continue; // the source table is gone; nothing to link to
        Table *res = resTblName.isEmpty() ? nullptr : effApp->table(resTblName);

        if (!srcTblName.isEmpty() && src->name() != srcTblName) {
            const QString oldPrefix = srcTblName + QLatin1Char('_');
            const QString newPrefix = src->name() + QLatin1Char('_');
            auto remapPrefix = [&](QString &title) {
                if (title.startsWith(oldPrefix))
                    title = newPrefix + title.mid(oldPrefix.size());
            };
            remapPrefix(link.srcCurveTitle);
            remapPrefix(link.outCurveTitle);
            remapPrefix(link.desiredOutTitle);
            for (QString &extra : link.extraCurveTitles)
                remapPrefix(extra);
        }

        link.app = effApp;
        link.graph = g;
        link.srcTable = src;
        link.resultTable = res;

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
            connect(g, &QObject::destroyed, this, [this, restoredId]() {
                const int idx = findLinkIndexById(restoredId);
                if (idx >= 0)
                    d_links.removeAt(idx);
            });
        }
        connectLinkSources(g, src);
    }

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

    static const QColor kBatchColors[] = { QColor(215, 35, 35),  QColor(25, 95, 195),
                                           QColor(25, 145, 70),  QColor(155, 55, 185),
                                           QColor(225, 125, 15), QColor(20, 155, 170) };

    for (int idx = 0; idx < sourceCurves.size(); ++idx) {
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
                            ? std::max(1, params.value(QStringLiteral("rightPoints")).toInt())
                            : std::max(1, pts / 2);
                    int leftPts = params.contains(QStringLiteral("leftPoints"))
                            ? std::max(1, params.value(QStringLiteral("leftPoints")).toInt())
                            : rightPts;
                    sf.setSmoothPoints(rightPts, leftPts);
                    const int maxOrder = std::max(1, leftPts + rightPts - 1);
                    sf.setPolynomOrder(
                            std::clamp(params.value(QStringLiteral("polyOrder"), 2).toInt(), 1,
                                       maxOrder));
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
            mgr->registerLink(effApp, g, srcTbl, srcTitle, newOut, op, params, opResultTbl);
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
    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("Manage Analysis Dialog Themes"));
    dlg.setMinimumSize(500, 380);
    QVBoxLayout *mainLay = new QVBoxLayout(&dlg);

    QHBoxLayout *topLay = new QHBoxLayout();
    topLay->addWidget(new QLabel(QObject::tr("Filter by Tool:"), &dlg));
    QComboBox *toolCombo = new QComboBox(&dlg);
    toolCombo->addItem(QObject::tr("(All Tools)"), QString());

    auto populateToolCombo = [&]() {
        QString curData = toolCombo->currentData().toString();
        toolCombo->blockSignals(true);
        toolCombo->clear();
        toolCombo->addItem(QObject::tr("(All Tools)"), QString());
        const auto &cache = themeMemoryCache();
        QStringList tids = cache.keys();
        if (!toolId.isEmpty() && !tids.contains(toolId))
            tids.append(toolId);
        tids.sort();
        for (const QString &t : tids) {
            toolCombo->addItem(t, t);
            if ((!curData.isEmpty() && t == curData) || (curData.isEmpty() && t == toolId))
                toolCombo->setCurrentIndex(toolCombo->count() - 1);
        }
        toolCombo->blockSignals(false);
    };
    populateToolCombo();
    topLay->addWidget(toolCombo, 1);
    mainLay->addLayout(topLay);

    QListWidget *themeList = new QListWidget(&dlg);
    mainLay->addWidget(themeList, 1);

    QPlainTextEdit *previewBox = new QPlainTextEdit(&dlg);
    previewBox->setReadOnly(true);
    previewBox->setMaximumHeight(110);
    previewBox->setPlaceholderText(QObject::tr("Select a saved theme to inspect its parameters..."));
    mainLay->addWidget(previewBox);

    auto refreshThemeList = [&]() {
        themeList->clear();
        previewBox->clear();
        QString filterTid = toolCombo->currentData().toString();
        const auto &cache = themeMemoryCache();
        for (auto it = cache.cbegin(); it != cache.cend(); ++it) {
            if (!filterTid.isEmpty() && it.key() != filterTid)
                continue;
            for (auto kt = it.value().cbegin(); kt != it.value().cend(); ++kt) {
                auto *item = new QListWidgetItem(
                        QStringLiteral("[%1] %2").arg(it.key(), kt.key()), themeList);
                item->setData(Qt::UserRole, it.key());
                item->setData(Qt::UserRole + 1, kt.key());
            }
        }
    };
    refreshThemeList();

    QObject::connect(toolCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                     [&](int) { refreshThemeList(); });

    QObject::connect(themeList, &QListWidget::currentItemChanged,
                     [&](QListWidgetItem *cur, QListWidgetItem *) {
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
    QPushButton *dupBtn = new QPushButton(QObject::tr("Duplicate / Rename..."), &dlg);
    QPushButton *delBtn = new QPushButton(QObject::tr("Delete Selected"), &dlg);
    actLay->addWidget(dupBtn);
    actLay->addWidget(delBtn);
    actLay->addStretch();
    mainLay->addLayout(actLay);

    QObject::connect(dupBtn, &QPushButton::clicked, [&]() {
        QListWidgetItem *cur = themeList->currentItem();
        if (!cur)
            return;
        QString tid = cur->data(Qt::UserRole).toString();
        QString oldName = cur->data(Qt::UserRole + 1).toString();
        bool ok = false;
        QString newName = QInputDialog::getText(&dlg, QObject::tr("Duplicate Theme"),
                                                QObject::tr("New theme name:"), QLineEdit::Normal,
                                                oldName + QStringLiteral("_Copy"), &ok);
        if (ok && !newName.trimmed().isEmpty()) {
            saveTheme(tid, newName.trimmed(), loadTheme(tid, oldName));
            populateToolCombo();
            refreshThemeList();
        }
    });

    QObject::connect(delBtn, &QPushButton::clicked, [&]() {
        QListWidgetItem *cur = themeList->currentItem();
        if (!cur)
            return;
        QString tid = cur->data(Qt::UserRole).toString();
        QString tname = cur->data(Qt::UserRole + 1).toString();
        deleteTheme(tid, tname);
        populateToolCombo();
        refreshThemeList();
    });

    QDialogButtonBox *btns = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    QObject::connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    mainLay->addWidget(btns);

    dlg.exec();
}
