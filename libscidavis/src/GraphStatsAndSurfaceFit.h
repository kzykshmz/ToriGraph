/***************************************************************************
    File                 : GraphStatsAndSurfaceFit.h
    Project              : ToriGraph (SciDAVis OriginPro 2021 Parity)
    Description          : 3D Surface Fitting, 2D Peak Analysis, and Graph
                           Statistical Analysis (Confidence Ellipse, ANOVA/t-Test
                           with Significance Brackets, ROC, Kaplan-Meier, PCA Biplot)
 ***************************************************************************/
#ifndef GRAPH_STATS_AND_SURFACE_FIT_H
#define GRAPH_STATS_AND_SURFACE_FIT_H

#include <QString>
#include <QStringList>
#include <QVector>

#include <limits>

class ApplicationWindow;
class Table;
class Matrix;
class Graph;
class Legend;
class MultiLayer;
class QwtHistogram;
class QwtPlotCurve;

class GraphStatsAndSurfaceFit
{
public:
    enum SurfaceModel {
        Plane2D = 0,
        Poly2DQuadratic = 1,
        Gauss2D = 2,
        Lorentz2D = 3,
        PseudoVoigt2D = 4,
        Exponential2D = 5,
        Chebyshev2D = 6,
        Custom2D = 7
    };

    struct SurfaceFitResult
    {
        bool converged = false;
        //! Empty when converged; otherwise why not (max iterations, no progress, failure)
        QString convergenceNote;
        int iterations = 0;
        double rSquare = 0.0;
        double adjRSquare = 0.0;
        double reducedChi2 = 0.0;
        QStringList paramNames;
        QVector<double> params;
        QVector<double> errors;
        Matrix *fittedMatrix = nullptr;
        Table *paramTable = nullptr;
    };

    struct NormalityResult
    {
        int n = 0;
        double mean = 0.0;
        double sd = 0.0;
        double min = 0.0;
        double max = 0.0;
        double shapiroWilkW = 0.0; // 0 for equal values: no test, the other statistics are NaN
        double shapiroWilkP = 1.0; // approximate for n > 5000, where isNormalAt005 takes the AD p
        double ksD = 0.0;
        double ksP = 1.0; // NaN for n < 5 (Lilliefors p not defined)
        double andersonDarlingA2 = 0.0;
        double andersonDarlingP = 1.0; // NaN for n < 8 (Stephens' p not defined)
        bool isNormalAt005 = true;
        Table *reportTable = nullptr;
        QwtPlotCurve *normalOverlayCurve = nullptr;
    };

    struct TwoWayANOVAResult
    {
        bool valid = false;
        double fFactorA = 0.0, pFactorA = 1.0;
        double fFactorB = 0.0, pFactorB = 1.0;
        double fInteraction = 0.0, pInteraction = 1.0;
        Table *reportTable = nullptr;
        MultiLayer *interactionGraph = nullptr;
    };

    struct WeibullPlotResult {
        bool valid = false;
        double modulusM = 0.0;        // shape beta / Weibull modulus m
        double modulusMSE = 0.0;
        double scaleSigma0 = 0.0;     // characteristic strength/life eta (63.2%)
        double scaleSigma0SE = 0.0;
        double thresholdGamma = 0.0;
        bool threeParameter = false;
        int censoredCount = 0;
        double b10Life = 0.0;
        double b50Life = 0.0;
        double rSquare = 0.0;
        double mleModulusM = 0.0;
        double mleModulusMSE = 0.0;
        double mleScaleSigma0 = 0.0;
        double mleScaleSigma0SE = 0.0;
        bool usedMle = false;
        QString error;              // reason when valid == false
        int excludedCount = 0;      // rows dropped (non-numeric or value <= 0)
        QString methodDescription;  // estimation method actually used (shown in log / callout)
        double logLikelihood = std::numeric_limits<double>::quiet_NaN(); // MLE only
        bool unbiased = false;      // JIS R 1625 bias correction applied to m
        double unbiasingFactor = 1.0; // B_n = 1 / (1 + 2.04 n^-1.1) (n <= 120), else 1
        double modulusMUncorrected = 0.0; // m before the bias correction
        QStringList notes;          // exclusions / method notes (also written to the log)
        Table *reportTable = nullptr;
        MultiLayer *weibullPlot = nullptr;
    };
    struct OutlierTestResult {
        bool valid = false;
        int n = 0;
        QVector<int> outlierRows;
        QVector<double> outlierValues;
        double primaryStatistic = 0.0; // Grubbs G, ESD R, or Dixon Q
        double testStatistic = 0.0;
        double criticalValue = 0.0;
        double pValue = 1.0; // NaN when only a bound is known (see pValueNote)
        QString pValueNote;  // e.g. "p > 0.10" (Dixon Q below the tabulated 10 % point)
        Table *reportTable = nullptr;
    };
    struct PassingBablokDemingResult {
        bool valid = false;
        int n = 0;
        double pbSlope = 0.0, pbSlopeCILow = 0.0, pbSlopeCIHigh = 0.0;
        double pbIntercept = 0.0, pbInterceptCILow = 0.0, pbInterceptCIHigh = 0.0;
        double cusumStat = 0.0, cusumLinearityP = 1.0;
        double demingSlope = 0.0, demingSlopeSE = 0.0, demingIntercept = 0.0, demingInterceptSE = 0.0;
        Table *summaryTable = nullptr;
        MultiLayer *comparisonPlot = nullptr;
        QString message; // why there is no result (more rows than kMaxPassingBablokRows)
    };
    static constexpr int kMaxPassingBablokRows = 10000;
    enum NonparamMethod { TestMannWhitneyU = 0, TestWilcoxonSignedRank = 1,
                          TestKruskalWallisDunn = 2, TestAutoSmartSwitch = 3 };
    struct NonparamResult {
        bool valid = false;
        QString chosenTestName;
        double statistic = 0.0; // U, W, H, or F/t
        double pValue = 1.0;
        Table *reportTable = nullptr;
        QString message; // why the test could not be run (valid == false)
    };
    struct KMeansResult {
        bool valid = false;
        int k = 2;
        double silhouetteScore = 0.0;
        QVector<int> assignments;
        Table *resultTable = nullptr;
        MultiLayer *clusterPlot = nullptr;
    };

    static SurfaceFitResult fitSurfaceXYZ(ApplicationWindow *app, Table *srcTable,
                                          const QString &xCol, const QString &yCol,
                                          const QString &zCol, SurfaceModel model = Gauss2D,
                                          const QString &customExpr = QString(),
                                          int gridSide = 40);
    static SurfaceFitResult fitSurfaceMatrix(ApplicationWindow *app, Matrix *srcMatrix,
                                             SurfaceModel model = Gauss2D,
                                             const QString &customExpr = QString());
    static Table *analyze2DPeaks(ApplicationWindow *app, Matrix *srcMatrix,
                                 int maxPeaks = 10, double prominenceFrac = 0.10,
                                 Graph *overlayGraph = nullptr);

    static QwtPlotCurve *addConfidenceEllipse(ApplicationWindow *app, Graph *g,
                                              const QString &curveTitle,
                                              double confLevel = 0.95,
                                              bool predictionEllipse = false);
    //! The numbers of the one-way ANOVA sheet. A statistic is infinite when its groups have no
    //! variation; the sheet leaves that cell empty.
    struct GroupComparisonResult
    {
        double fStatistic = 0.0;
        double pValue = 1.0;
        int dfBetween = 0;
        int dfWithin = 0;
        struct Pair
        {
            QString groupA, groupB;
            double meanDiff = 0.0;
            double se = 0.0;
            double statistic = 0.0;
            double df = 0.0;
            double pRaw = 1.0;
            double pAdj = 1.0;
        };
        QVector<Pair> pairs;
    };
    static Table *runGroupComparisonAndAnnotate(ApplicationWindow *app, Table *srcTable,
                                                const QStringList &colNames,
                                                Graph *annotateGraph = nullptr,
                                                GroupComparisonResult *resultOut = nullptr);
    static MultiLayer *plotROCCurve(ApplicationWindow *app, Table *srcTable,
                                    const QString &stateCol, const QString &scoreCol,
                                    double *aucOut = nullptr);
    static MultiLayer *plotKaplanMeier(ApplicationWindow *app, Table *srcTable,
                                       const QString &timeCol, const QString &eventCol,
                                       const QString &groupCol = QString(),
                                       double *logRankPOut = nullptr,
                                       QString *noticeOut = nullptr);
    static MultiLayer *runPCAAndBiplot(ApplicationWindow *app, Table *srcTable,
                                       const QStringList &colNames,
                                       Table **scoresTableOut = nullptr,
                                       bool standardize = true);

    static NormalityResult runNormalityTest(ApplicationWindow *app, Table *srcTable,
                                            const QString &colName,
                                            Graph *histogramGraphToOverlay = nullptr);
    //! The normal curve runNormalityTest() lays over the histogram \a hist and the text of its
    //! box, for the present data. No points when the test needs more, or different, values.
    static QString normalityOverHistogram(const QwtHistogram *hist, QVector<double> &x,
                                          QVector<double> &y);
    static MultiLayer *plotBlandAltman(ApplicationWindow *app, Table *srcTable,
                                       const QString &methodACol, const QString &methodBCol,
                                       double *meanBiasOut = nullptr,
                                       double *loaLowerOut = nullptr,
                                       double *loaUpperOut = nullptr);
    static TwoWayANOVAResult runTwoWayANOVA(ApplicationWindow *app, Table *srcTable,
                                            const QString &factorACol,
                                            const QString &factorBCol,
                                            const QString &responseCol,
                                            bool plotInteraction = true);

    static WeibullPlotResult plotWeibullProbability(
            ApplicationWindow *app, Table *srcTable, const QString &dataCol,
            const QString &censorCol = QString(),
            int censorCoding = 0 /*0: 1=Failure/0=Censored (KM standard); 1: 0=Failure/1=Censored*/,
            bool fitThreeParam = false,
            bool useMle = false,
            bool createPlot = true,
            bool jisUnbiasMle = false /*JIS R 1625 B_n correction of m (MLE, complete, 2-param)*/);
    //! JIS R 1625:2010 bias-correction factor of the ML Weibull modulus for n specimens:
    //! B_n = 1 / (1 + 2.04 n^-1.1) for n <= 120, 1 otherwise.
    static double jisR1625UnbiasingFactor(int n);
    //! Upper tail P(Q >= q) of the studentized range of k means with df degrees of freedom
    //! (Tukey HSD / Games-Howell adjusted p; scipy.stats.studentized_range.sf).
    static double studentizedRangeSurvival(double q, int k, double df);
    //! Two-sided Dunnett adjusted p of |t| for treatments of the given sizes against a control
    //! of nCtrl values, with df degrees of freedom.
    static double dunnettTwoSidedSurvival(double absT, double df, const QVector<double> &treatSizes,
                                          double nCtrl);
    static PassingBablokDemingResult runPassingBablokDeming(
            ApplicationWindow *app, Table *srcTable, const QString &colXName,
            const QString &colYName, double errorVarianceRatioLambda = 1.0,
            bool createPlot = true);
    static OutlierTestResult runOutlierTest(ApplicationWindow *app, Table *srcTable,
                                            const QString &colName,
                                            int method = 0 /*0=Grubbs, 1=GeneralizedESD, 2=DixonQ*/,
                                            double alpha = 0.05, int maxOutliers = 5,
                                            bool maskDetectedOutliers = false);
    static NonparamResult runNonparametricComparison(ApplicationWindow *app, Table *srcTable,
                                                     const QStringList &colNames,
                                                     NonparamMethod method = TestAutoSmartSwitch,
                                                     Graph *annotateGraph = nullptr);
    static MultiLayer *plotPairedComparison(ApplicationWindow *app, Table *srcTable,
                                            const QString &beforeCol, const QString &afterCol,
                                            bool useWilcoxon = false, double *pValueOut = nullptr);
    static MultiLayer *plotCorrelationMatrixHeatmap(ApplicationWindow *app, Table *srcTable,
                                                    const QStringList &colNames,
                                                    bool spearmanRank = false,
                                                    Matrix **corrMatrixOut = nullptr);
    static KMeansResult runKMeansClustering(ApplicationWindow *app, Table *srcTable,
                                            const QStringList &colNames, int k = 3,
                                            bool plotClusters = true);
    static MultiLayer *plotHierarchicalDendrogram(ApplicationWindow *app, Table *srcTable,
                                                  const QStringList &colNames,
                                                  int linkage = 0 /*0=Ward,1=Complete,2=Average*/);

    struct TTestResult
    {
        bool valid = false;
        int mode = 0; // 0=OneSample, 1=TwoSample, 2=Paired
        int tail = 0; // 0=TwoSided, 1=Upper, 2=Lower
        int n1 = 0;
        int n2 = 0;
        double mean1 = 0.0;
        double mean2 = 0.0;
        double sd1 = 0.0;
        double sd2 = 0.0;
        double meanDiff = 0.0;
        double tStudent = 0.0;
        double dfStudent = 0.0;
        double pStudent = 1.0;
        double tWelch = 0.0;
        double dfWelch = 0.0;
        double pWelch = 1.0;
        double fVariance = 1.0;
        double pVariance = 1.0;
        double ciLow = 0.0;
        double ciHigh = 0.0;
        double alpha = 0.05;
        Table *resultTable = nullptr;
    };

    enum TTestMode { TTestOneSample = 0, TTestTwoSample = 1, TTestPaired = 2 };
    enum TTestTail { TailTwoSided = 0, TailUpper = 1, TailLower = 2 };

    static TTestResult runTTest(ApplicationWindow *app, Table *srcTable, const QString &col1Name,
                                const QString &col2Name, TTestMode mode, double testMean = 0.0,
                                TTestTail tail = TailTwoSided, double alpha = 0.05,
                                bool createSheet = true);

    static void showSurfaceFitDialog(ApplicationWindow *app);
    static void show2DPeakDialog(ApplicationWindow *app);
    static void showConfidenceEllipseDialog(ApplicationWindow *app, Graph *g = nullptr);
    static void showGroupComparisonDialog(ApplicationWindow *app, Graph *g = nullptr);
    static void showTTestDialog(ApplicationWindow *app, TTestMode initialMode = TTestTwoSample);
    static void showROCDialog(ApplicationWindow *app);
    static void showKaplanMeierDialog(ApplicationWindow *app);
    static void showPCADialog(ApplicationWindow *app);
    static void showNormalityDialog(ApplicationWindow *app, Graph *g = nullptr);
    static void showBlandAltmanDialog(ApplicationWindow *app);
    static void showTwoWayANOVADialog(ApplicationWindow *app);
    static void showWeibullDialog(ApplicationWindow *app);
    static void showPassingBablokDemingDialog(ApplicationWindow *app);
    static void showOutlierTestDialog(ApplicationWindow *app);
    static void showNonparametricDialog(ApplicationWindow *app, Graph *g = nullptr);
    static void showPairedComparisonDialog(ApplicationWindow *app);
    static void showCorrelationMatrixDialog(ApplicationWindow *app);
    static void showClusteringDialog(ApplicationWindow *app);
    static double placeCalloutAutoAvoid(Graph *g, Legend *box, int marginPx = 14);
};

#endif // GRAPH_STATS_AND_SURFACE_FIT_H
