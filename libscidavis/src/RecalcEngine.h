/***************************************************************************
    File                 : RecalcEngine.h
    Project              : ToriGraph (SciDAVis OriginPro 2021 Parity)
    Description          : OriginPro Dynamic Recalculation Engine ("Green Lock"),
                           Batch Repeat for All Curves, and Dialog Theme Manager
 ***************************************************************************/
#ifndef RECALC_ENGINE_H
#define RECALC_ENGINE_H

#include <QDialog>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include "table/RowRange.h"

class ApplicationWindow;
class Column;
class Graph;
class Legend;
class Table;
class QWidget;

class RecalcManager : public QObject
{
    Q_OBJECT
public:
    enum RecalcMode { Auto = 0, Manual = 1, Disabled = 2 };
    enum OpType {
        OpLinearFit = 0,
        OpPolyFit = 1,
        OpNonLinearBuiltIn = 2,
        OpMultiPeakFit = 3,
        OpSmooth = 4,
        OpNormalize = 5,
        OpDifferentiate = 6,
        OpRobustFit = 7,
        OpPiecewiseFit = 8,
        OpIIRFilter = 9,
        OpSavGolDeriv = 10,
        OpWaveletDenoise = 11,
        OpInterpolate = 12,
        OpIntegrate = 13
    };

    //! Per-window manager. app == nullptr (or no argument) returns the legacy default instance.
    //! A manager created for a window is released automatically when that window is destroyed.
    static RecalcManager *instance(ApplicationWindow *app = nullptr);
    //! Lookup existing per-window (or default) manager without creating one.
    static RecalcManager *existing(ApplicationWindow *app = nullptr);

    void beginDeferAutoRecalc();
    void endDeferAutoRecalc();

    class ScopedDeferAutoRecalc
    {
    public:
        explicit ScopedDeferAutoRecalc(RecalcManager *mgr = nullptr) : d_mgr(mgr)
        {
            if (d_mgr)
                d_mgr->beginDeferAutoRecalc();
        }
        ~ScopedDeferAutoRecalc()
        {
            if (d_mgr)
                d_mgr->endDeferAutoRecalc();
        }
        ScopedDeferAutoRecalc(const ScopedDeferAutoRecalc &) = delete;
        ScopedDeferAutoRecalc &operator=(const ScopedDeferAutoRecalc &) = delete;
        ScopedDeferAutoRecalc(ScopedDeferAutoRecalc &&other) noexcept : d_mgr(other.d_mgr)
        {
            other.d_mgr.clear();
        }
        ScopedDeferAutoRecalc &operator=(ScopedDeferAutoRecalc &&other) noexcept
        {
            if (this != &other) {
                if (d_mgr)
                    d_mgr->endDeferAutoRecalc();
                d_mgr = other.d_mgr;
                other.d_mgr.clear();
            }
            return *this;
        }

    private:
        QPointer<RecalcManager> d_mgr;
    };

    //! Global switch. It does not overwrite the mode of the links: Manual holds back the
    //! automatic recalculation of every link, Disabled stops recalculation altogether, and Auto
    //! lets each link follow its own mode again (N1-01).
    void setRecalcMode(RecalcMode mode);
    RecalcMode recalcMode() const { return d_mode; }
    //! Mode chosen for the link itself (dialog / lock badge), independent of the global switch.
    RecalcMode linkRecalcMode(int linkId) const;
    //! Mode the link actually runs with: the stricter of its own mode and the global switch.
    RecalcMode effectiveLinkRecalcMode(int linkId) const;
    void setLinkRecalcMode(int linkId, RecalcMode mode);
    //! Set the mode of the links of one graph only (lock badge menu). Other graphs and the
    //! worksheet links keep theirs (N1-01).
    void setGraphRecalcMode(Graph *g, RecalcMode mode);
    //! Ids of the links of graph g (g == nullptr: the graphless worksheet links).
    QVector<int> linkIds(Graph *g = nullptr) const;
    //! Parameters stored with a link (empty if the id is unknown).
    QVariantMap linkParams(int linkId) const;
    Table *linkResultTable(int linkId) const;
    bool isRecalculating() const { return d_recalculating; }

    int registerLink(ApplicationWindow *app, Graph *g, Table *srcTable,
                     const QString &srcCurveTitle, const QString &outCurveTitle,
                     OpType op, const QVariantMap &params = QVariantMap(),
                     Table *resultTable = nullptr, RecalcMode mode = Auto,
                     Table *plotTable = nullptr);
    //! The text box with the results of the link; its text follows a recalculation.
    void setLinkSummaryMarker(int linkId, const Legend *marker);
    void setLinkSummaryMarkerId(int linkId, long markerId);
    void setLinkExtraCurveTitles(int linkId, const QStringList &titles);
    void removeLinksForGraph(Graph *g);
    int activeLinkCount(Graph *g = nullptr) const;
    bool hasDirtyLinks(Graph *g = nullptr) const;
    int recalculateAll(Graph *filterGraph = nullptr);
    //! Runs the links that are set to Auto and out of date.
    void recalculatePending();
    //! Number of the last change of a worksheet. An Undo step of a graph keeps it, see
    //! markLinksOlderThanData().
    quint64 dataSequence() const { return d_event_seq; }
    //! Marks the links of \a g whose data were changed after the change number \a since as out of
    //! date. True if there are any.
    bool markLinksOlderThanData(Graph *g, quint64 since);
    void updateLockBadge(Graph *g);

    //! Error text of the last failed recalculation (empty if the links are healthy).
    //! g == nullptr looks at every link; otherwise only the links of that graph.
    QString lastError(Graph *g = nullptr) const;
    QString lastErrorForLink(int linkId) const;

    //! Serialize the links of one graph (single-line XML fragment, empty if it has none).
    QString saveLinksXmlForGraph(const Graph *g) const;
    //! Recreate links from saveLinksXmlForGraph() output. Does not recalculate.
    void restoreLinkXmlForGraph(ApplicationWindow *app, Graph *g, const QString &xml);
    //! Give graph g, a copy, the links of the graph that saveLinksXmlForGraph() was called for.
    //! The result sheets stay with the links of the original graph unless takeResultSheets is
    //! set (the original is closed); links that then have nothing to update are left out.
    void copyLinksToGraph(ApplicationWindow *app, Graph *g, const QString &xml,
                          bool takeResultSheets = false);
    //! Serialize graphless worksheet analysis links as a single-line XML record (empty if none).
    QString saveWorksheetLinksXml() const;
    //! Recreate graphless worksheet links from saveWorksheetLinksXml() output. Does not recalculate.
    //! renamedTables holds (saved name, name in this project) pairs of the tables renamed while
    //! a project was appended; the links are bound to the renamed tables (N1-06).
    void restoreWorksheetLinksXml(ApplicationWindow *app, const QString &xml,
                                  const QStringList &renamedTables = QStringList());
    //! Reference-only updates after a table / column rename (links are not made dirty).
    //! notifyColumnRenamed takes short column names (without the "<table>_" prefix).
    void notifyTableRenamed(const QString &oldName, const QString &newName);
    void notifyColumnRenamed(const QString &tblName, const QString &oldCol,
                             const QString &newCol);

    static void repeatForAllCurves(ApplicationWindow *app, Graph *g, OpType op,
                                   const QVariantMap &params = QVariantMap());

    //! Mark an analysis output table produced by a non-recalculable operation as stale whenever
    //! its source table is modified (A-39).
    void markStaticResultTable(Table *srcTable, Table *outTable, const QString &opLabel);

    //! Format a numeric range bound cleanly (e.g. 14.8059273422562 -> 14.8059, tiny noise -> 0).
    static QString formatNaturalRangeBound(double value, double spanHint = 0.0, int sigDigits = 6);
    //! Parse a scalar expression or locale number cleanly.
    static bool parseRangeScalar(const QString &text, double *outVal);
    //! Create or append a named sheet inside srcTable's workbook with A/B/... short names (A-11, B-103).
    static Table *createWorkbookResultSheet(ApplicationWindow *app, Table *srcTable,
                                            const QString &sheetPrefix, int rows, int cols,
                                            const QString &windowLabel = QString(),
                                            bool activateSheet = false);
    //! Copy X values from srcX to dstX preserving DateTime column mode & format if applicable (B-103).
    static void copySourceXColumn(const Column *srcX, Column *dstX, const std::vector<double> &xVals);
    //! Resolve the backing source Table of a curve on Graph g (nullptr if none).
    static Table *sourceTableForCurve(Graph *g, const QString &curveTitle);
    //! Store the part of the curve chosen with the graph's data selectors as the X range of a
    //! link; without such a selection the range stays automatic.
    static void storeSelectedRange(Graph *g, const QString &curveTitle, QVariantMap &params);
    //! X column name that stands for the row numbers (never the name of a column). An empty name
    //! means the X column of the Y column, as in links saved for "(Row Index)" before.
    static QString rowIndexColumn() { return QStringLiteral("\001rows"); }
    //! Shared helper to read numeric/DateTime X,Y pairs from a Table without creating a Graph.
    static bool readTableXYData(Table *t, const QString &xColName, const QString &yColName,
                                int startRow, int endRow, double xFrom, double xTo, bool sortByX,
                                std::vector<double> &outX, std::vector<double> &outY,
                                std::vector<size_t> &outIndices, Column **outXCol = nullptr,
                                Column **outYCol = nullptr);
    //! Populate a newly created workbook result sheet for a Fit object (A-11, B-103).
    static Table *writeFitResultSheet(ApplicationWindow *app, Table *srcTable,
                                      const QString &sheetPrefix, const QString &title,
                                      const QStringList &paramNames,
                                      const std::vector<double> &values,
                                      const std::vector<double> &errors, double r2, double chi2dof,
                                      int dof, double rss, bool activateSheet = false);
    //! Populate a newly created workbook result sheet for a 2-column (X, Y) curve analysis (A-11, B-103).
    static Table *writeCurveResultSheet(ApplicationWindow *app, Table *srcTable,
                                        const QString &sheetPrefix, const QString &title,
                                        const Column *srcXCol, const QString &yLongName,
                                        const QString &yUnits, const std::vector<double> &xVals,
                                        const std::vector<double> &yVals,
                                        bool activateSheet = false);
    //! Record & retrieve the last executed X-Function tool id / settings (A-10).
    static void recordLastAnalysisTool(const QString &toolId, const QVariantMap &settings);
    static QString lastAnalysisToolId();
    static QVariantMap lastAnalysisSettings(const QString &toolId);

signals:
    //! Emitted when a link could not be recalculated. The previous output is left untouched.
    void linkFailed(Graph *g, const QString &message);

private slots:
    void onTableDataModified(Table *t, const QString &colName);
    void onGraphDestroyed(QObject *obj);

private:
    explicit RecalcManager(ApplicationWindow *app = nullptr);

    struct RecalcLink
    {
        int id = 0;
        QPointer<ApplicationWindow> app;
        QPointer<Graph> graph;
        QPointer<Table> srcTable;
        QString srcCurveTitle;
        QString outCurveTitle;
        QString desiredOutTitle;
        QStringList extraCurveTitles;
        OpType op = OpLinearFit;
        QVariantMap params;
        //! Worksheet input: the rows "startRow" to "endRow" of the parameters, as they move when
        //! rows are inserted or removed (paramsNow()). The whole worksheet: nothing to follow.
        mutable future::RowRange rows;
        QPointer<Table> resultTable;
        //! Hidden table of a result drawn on a graph of its own (derivative graph, N1-03).
        QPointer<Table> plotTable;
        //! Worksheet with the weights of a weighted fit (often the source worksheet).
        QPointer<Table> weightTable;
        long summaryMarkerId = -1;
        RecalcMode mode = Auto;
        bool dirty = false;
        //! The output curve has been on the graph: if it is missing now, the user deleted it.
        bool drawn = false;
        quint64 lastExecSeq = 0;
        QString lastError;
    };

    struct PendingTableMod
    {
        QPointer<Table> table;
        QString colName;
        quint64 seq = 0;
    };

    class ScopedPendingModDrain
    {
    public:
        explicit ScopedPendingModDrain(RecalcManager *mgr = nullptr) : d_mgr(mgr)
        {
            if (d_mgr)
                ++d_mgr->d_pending_drain_depth;
        }
        ~ScopedPendingModDrain()
        {
            if (d_mgr) {
                --d_mgr->d_pending_drain_depth;
                if (d_mgr->d_pending_drain_depth == 0 && !d_mgr->d_recalculating
                    && !d_mgr->d_draining_pending_mods) {
                    if (!d_mgr->d_pending_table_mods.isEmpty())
                        d_mgr->drainPendingTableMods();
                    else
                        d_mgr->d_pass_exec_counts.clear();
                }
            }
        }
        ScopedPendingModDrain(const ScopedPendingModDrain &) = delete;
        ScopedPendingModDrain &operator=(const ScopedPendingModDrain &) = delete;

    private:
        QPointer<RecalcManager> d_mgr;
    };

    bool isLinkAlive(const RecalcLink &lnk) const;
    RecalcMode effectiveMode(const RecalcLink &lnk) const;
    int findLinkIndexById(int id) const;
    bool executeLinkById(int id);
    bool executeLink(RecalcLink &link);
    void enqueuePendingTableMod(Table *t, const QString &colName);
    void drainPendingTableMods();
    void processTableDataModified(Table *t, const QString &colName, quint64 minModSeq,
                                  QHash<int, int> &execCountsInPass,
                                  QVector<QPointer<Graph>> &touchedGraphs);
    void reportLinkFailure(const RecalcLink &link, const QString &message);
    void connectLinkSources(Graph *g, Table *srcTable, Table *resultTable = nullptr);
    //! Finds the worksheet with the weights of the link and watches it for changes.
    void bindWeightTable(RecalcLink &link);
    //! The rows of a link with worksheet input (RecalcLink::rows).
    static future::RowRange inputRows(const RecalcLink &link);
    //! The parameters of the link with the rows as they are numbered now.
    static QVariantMap paramsNow(const RecalcLink &link);
    QString serializeLinksXml(const QVector<const RecalcLink *> &links, const Graph *g) const;
    void restoreLinksXmlInternal(ApplicationWindow *app, Graph *g, const QString &xml,
                                 const QStringList &renamedTables = QStringList());
    void pruneDeadLinks();

    QPointer<ApplicationWindow> d_app;
    RecalcMode d_mode = Auto;
    bool d_recalculating = false;
    bool d_in_mod_dispatch = false;
    bool d_draining_pending_mods = false;
    int d_pending_drain_depth = 0;
    int d_defer_auto_depth = 0;
    bool d_has_deferred_dirty = false;
    quint64 d_event_seq = 0;
    int d_next_id = 1;
    QVector<RecalcLink> d_links;
    QVector<PendingTableMod> d_pending_table_mods;
    QHash<int, int> d_pass_exec_counts;
};

class DialogThemeManager
{
public:
    static void saveTheme(const QString &toolId, const QString &themeName,
                          const QVariantMap &settings);
    static QVariantMap loadTheme(const QString &toolId, const QString &themeName);
    static QStringList themeNames(const QString &toolId = QString());
    static void deleteTheme(const QString &toolId, const QString &themeName);
    static void showManageThemesDialog(QWidget *parent, const QString &toolId = QString());
};

class QComboBox;
class QCheckBox;
class QLineEdit;
class QLabel;
class QSpinBox;
class QToolButton;
class QDoubleSpinBox;
class QGroupBox;
class QVBoxLayout;

//! Reusable Origin-style X-Function dialog frame (A-10, C-59, A-11, A-39).
class XFunctionDialogFrame : public QObject
{
    Q_OBJECT
public:
    enum OutputDestination { OutputSourceWorkbookSheet = 0, OutputNewWorkbook = 1, OutputNone = 2 };

    XFunctionDialogFrame(const QString &toolId, ApplicationWindow *app, QWidget *dialogParent,
                         bool showRangeBounds = true, bool showPlotResultCheck = true,
                         bool defaultPlotResult = true);

    void addToLayout(QVBoxLayout *parentLayout, QWidget *settingsGroup);

    //! Initialize input sources from Graph and/or active Table without plotting a temp graph.
    void initializeInput(Graph *g, Table *activeTbl = nullptr);
    void setActiveCurveName(const QString &curveName);

    Graph *graph() const { return d_graph; }
    //! The chosen worksheet; nullptr when it has been deleted since the dialog was opened.
    Table *selectedTable() const;
    //! False (with a message) when the graph or worksheet of the dialog no longer exists.
    bool checkInput();
    QString selectedCurveName() const;
    //! The short name, or RecalcManager::rowIndexColumn() for "(Row Index)".
    QString selectedXColumnName() const;
    QString selectedYColumnName() const;
    int selectedStartRow() const;
    int selectedEndRow() const;
    double effectiveFrom(bool *ok = nullptr) const;
    double effectiveTo(bool *ok = nullptr) const;
    void setRangeFromExact(double lo, double hi);
    //! True while the X range is the full data range the dialog filled in (not edited, not taken
    //! from the graph's data selector).
    bool isRangeAuto() const;
    //! True when the row range runs to the last row of the worksheet.
    bool rowsRunToEnd() const;
    //! Store the input range of the dialog in recalculation link parameters. An X range left at
    //! its default is stored as automatic (no xFrom/xTo) so that a recalculation uses the full
    //! range of the data at that time; a row range that runs to the end is stored as endRow = -1
    //! (N1-05). worksheetInput also stores the X/Y columns and the start row.
    void writeRangeParams(QVariantMap &params, double xFrom, double xTo,
                          bool worksheetInput) const;

    RecalcManager::RecalcMode selectedRecalcMode() const;
    void setSelectedRecalcMode(RecalcManager::RecalcMode mode);

    OutputDestination outputDestination() const;
    void setOutputDestination(OutputDestination dest);
    bool plotResultToGraph() const;
    void setPlotResultToGraph(bool on);
    //! The dialog can draw the result of worksheet input on a new graph; without this the
    //! check box is only offered for a curve of a graph.
    void setPlotsWorksheetInput(bool on);
    bool writeToLog() const;
    void setWriteToLog(bool on);

    //! Snapshot / restore common frame fields into a theme QVariantMap.
    void writeCommonTheme(QVariantMap &map) const;
    void applyCommonTheme(const QVariantMap &map);

    QComboBox *curveCombo() const { return d_curve_combo; }
    QComboBox *recalcCombo() const { return d_recalc_combo; }
    QComboBox *outputDestCombo() const { return d_output_combo; }
    QCheckBox *plotResultCheckBox() const { return d_plot_result_check; }
    QLineEdit *fromEdit() const { return d_from_edit; }
    QLineEdit *toEdit() const { return d_to_edit; }
    QToolButton *rangeMenuButton() const { return d_range_menu_btn; }
    QComboBox *themeCombo() const { return d_theme_combo; }

signals:
    void inputSelectionChanged();
    void themeLoaded(const QVariantMap &settings);
    void themeRequestedForSave(QVariantMap &outSettings);

private slots:
    void onCurveChanged(int);
    void onTableChanged(int);
    void onGraphDataRangeChanged();
    void onThemeActivated(int idx);
    void onSaveThemeClicked();
    void onManageThemesClicked();
    void updateRangeFromCurrentSelection();

private:
    void refreshThemeCombo();
    void populateTablesAndCols(Table *preferredTbl);
    void updatePlotResultCheck();
    void applyRangeDisplay(double lo, double hi);

    QString d_tool_id;
    QPointer<ApplicationWindow> d_app;
    QWidget *d_dlg = nullptr;
    QPointer<Graph> d_graph;
    bool d_show_range = true;
    bool d_show_plot_check = true;
    bool d_default_plot_result = true;
    bool d_plots_worksheet = false;

    QComboBox *d_theme_combo = nullptr;
    QComboBox *d_recalc_combo = nullptr;
    QComboBox *d_curve_combo = nullptr;
    QComboBox *d_table_combo = nullptr;
    QComboBox *d_xcol_combo = nullptr;
    QComboBox *d_ycol_combo = nullptr;
    QSpinBox *d_row_from = nullptr;
    QSpinBox *d_row_to = nullptr;
    QLabel *d_rows_note = nullptr; //!< names rows in the range that are not selected
    QWidget *d_curve_row_widget = nullptr;
    QWidget *d_table_rows_widget = nullptr;

    QLineEdit *d_from_edit = nullptr;
    QLineEdit *d_to_edit = nullptr;
    QToolButton *d_range_menu_btn = nullptr;
    double d_exact_from = 0.0;
    double d_exact_to = 0.0;
    bool d_range_auto = true;
    QString d_default_from_text;
    QString d_default_to_text;

    QComboBox *d_output_combo = nullptr;
    QCheckBox *d_plot_result_check = nullptr;
    QCheckBox *d_write_log_check = nullptr;
};

//! Unified X-Function Linear Fit dialog (A-10, A-11, A-39).
class LinearFitXDialog : public QDialog
{
    Q_OBJECT
public:
    LinearFitXDialog(ApplicationWindow *app, Graph *g = nullptr, Table *t = nullptr,
                     QWidget *parent = nullptr);
    void applySettings(const QVariantMap &s);
    QVariantMap currentSettings() const;

public slots:
    void accept() override;

private:
    QPointer<ApplicationWindow> d_app;
    XFunctionDialogFrame *d_frame = nullptr;
    QCheckBox *d_apparent_check = nullptr;
    QCheckBox *d_summary_box_check = nullptr;
    QCheckBox *d_two_points_check = nullptr;
};

//! Unified X-Function Integration dialog (A-10, A-11, A-39).
class IntegrationXDialog : public QDialog
{
    Q_OBJECT
public:
    IntegrationXDialog(ApplicationWindow *app, Graph *g = nullptr, Table *t = nullptr,
                       QWidget *parent = nullptr);
    void applySettings(const QVariantMap &s);
    QVariantMap currentSettings() const;

public slots:
    void accept() override;

private:
    QPointer<ApplicationWindow> d_app;
    XFunctionDialogFrame *d_frame = nullptr;
    QComboBox *d_method_combo = nullptr;
    QCheckBox *d_show_formula_check = nullptr;
};

//! Unified X-Function Differentiation dialog (A-10, A-11, A-39).
class DifferentiationXDialog : public QDialog
{
    Q_OBJECT
public:
    DifferentiationXDialog(ApplicationWindow *app, Graph *g = nullptr, Table *t = nullptr,
                           QWidget *parent = nullptr);
    void applySettings(const QVariantMap &s);
    QVariantMap currentSettings() const;

public slots:
    void accept() override;

private:
    QPointer<ApplicationWindow> d_app;
    XFunctionDialogFrame *d_frame = nullptr;
};

#endif // RECALC_ENGINE_H
