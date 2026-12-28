/***************************************************************************
    File                 : FitDialog.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Fit Wizard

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
#include "FitDialog.h"
#include "core/Project.h"
#include "MuParserScript.h"
#include "MyParser.h"
#include "ApplicationWindow.h"
#include "ColorButton.h"
#include "Fit.h"
#include "Legend.h"
#include "MultiPeakFit.h"
#include "PlotCurve.h"
#include "ExponentialFit.h"
#include "PolynomialFit.h"
#include "PluginFit.h"
#include "NonLinearFit.h"
#include "RecalcEngine.h"
#include "SigmoidalFit.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Table.h"
#include "Workbook.h"
#include "future/core/column/Column.h"
#include <muParserError.h>
#include <QUndoStack>

#include <QListWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QLineEdit>
#include <QLayout>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include <QStackedWidget>
#include <QWidget>
#include "SafeModalDialog.h"
#include <QMessageBox>
#include <QComboBox>
#include <QWidgetList>
#include <QRadioButton>
#include <QFileDialog>
#include <QGroupBox>
#include <QInputDialog>
#include <QLibrary>
#include <QLocale>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QApplication>
#include <QFileInfo>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSet>
#include <QHash>
#include <QPair>
#include <QPointer>
#include <QVector>
#include <QAbstractItemView>
#include <QCompleter>
#include <QKeyEvent>
#include <QStringListModel>
#include <mutex>
#include "I18nJapanese.h"
#include <qwt_plot_curve.h>
#include <stdio.h>
#include <cmath>
#include <limits>
#include <vector>

namespace {

void registerFitDialogJapaneseStrings()
{
    static std::once_flag s_once;
    std::call_once(s_once, []() {
        auto reg = [](const char *en, const char *ja) {
            ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                      QString::fromUtf8(ja));
        };
        reg("Search models:", "モデルを検索:");
        reg("Type part of a name or description (e.g. gauss, voigt, arrhenius)",
            "名前や説明の一部を入力(例: gauss, voigt, arrhenius)");
        reg("Recently used:", "最近使ったモデル:");
        reg("Models you fitted recently (up to 8)", "最近フィットに使ったモデル (最大 8 件)");
        reg("Choose a recent model", "最近使ったモデルから選ぶ");
        reg("(none yet)", "(まだありません)");
        reg("Select Range on &Graph", "グラフ上で範囲を選択(&G)");
        reg("Activate range selectors on the graph to pick From/To x interactively",
            "グラフ上の範囲セレクターを起動し、xの開始・終了範囲をマウスで選びます");
        reg("Next (Parameters && Fit) >>", "次へ (パラメータとフィット) >>");
        reg("Show Fit Results Box on Graph", "グラフにフィット結果ボックスを表示");
        reg("The fit did not converge.", "フィットが収束していません。");
        reg("The curve and parameters shown are the last iterate. Check the initial values, "
            "increase the number of iterations, or fix some parameters, and fit again.",
            "表示中の曲線とパラメータは最後の反復値です。初期値を見直す、反復回数を増やす、"
            "一部のパラメータを固定する、などをしてからフィットし直してください。");
        reg("Nonlinear Curve Fit", "非線形曲線フィット");
        reg("Worksheet Input", "ワークシート入力");
        reg("X Column", "X 列");
        reg("Y Column", "Y 列");
        reg("Auto &Guess", "初期値自動推定(&G)");
        reg("&1 Iteration", "1回反復(&1)");
        reg("&Fit until Converged", "収束するまでフィット(&F)");
        reg("Plot Fit Curve", "フィット曲線を描画");
        reg("Report Sheet in Workbook", "ブックに結果シート出力");
        reg("Parameters initialized", "パラメータ初期化完了");
        reg("1 iteration completed", "1回反復完了");
        reg("Fit converged", "フィット収束");
        reg("Fit stopped before convergence", "未収束で停止");
    });
}

// C4-4: VoigtApprox has exactly the same formula and parameters as PseudoVoigt1, so the
// dialog lists only PseudoVoigt1 and maps the duplicate name onto it.
bool isRedundantBuiltInModel(const QString &name)
{
    return name.compare(QStringLiteral("VoigtApprox"), Qt::CaseInsensitive) == 0;
}

QString canonicalDialogModelName(const QString &name)
{
    return isRedundantBuiltInModel(name) ? QStringLiteral("PseudoVoigt1") : name;
}

class FitPreviewCurveItem : public QwtPlotCurve
{
public:
    explicit FitPreviewCurveItem(QwtPlotCurve **slotRef, const QString &title)
        : QwtPlotCurve(title), d_slot_ref(slotRef)
    {
        setItemAttribute(QwtPlotItem::Legend, false);
        setRenderHint(QwtPlotItem::RenderAntialiased, true);
    }

    ~FitPreviewCurveItem() override
    {
        if (d_slot_ref && *d_slot_ref == this)
            *d_slot_ref = nullptr;
    }

private:
    QwtPlotCurve **d_slot_ref = nullptr;
};

class ModelSearchReturnFilter : public QObject
{
public:
    explicit ModelSearchReturnFilter(QLineEdit *edit) : QObject(edit), d_edit(edit) { }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == d_edit && event && event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                if (d_edit)
                    QMetaObject::invokeMethod(d_edit, "returnPressed", Qt::DirectConnection);
                ke->accept();
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QLineEdit *d_edit = nullptr;
};

QString formatLocaleScalar(double val, char fmt = 'g', int prec = 15)
{
    QLocale loc = QLocale();
    loc.setNumberOptions(loc.numberOptions() | QLocale::OmitGroupSeparator);
    return loc.toString(val, fmt, prec);
}

bool parseLocaleOrCScalar(const QString &trimmed, double *outVal)
{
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
    if (!(curLoc.numberOptions() & (QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator))) {
        val = curLoc.toDouble(trimmed, &ok);
        if (ok && std::isfinite(val)) {
            if (outVal)
                *outVal = val;
            return true;
        }
    }
    return false;
}

bool evalScalarExpr(const QString &raw, double *out, QString *errMsg = nullptr)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        if (errMsg)
            *errMsg = QObject::tr("Expression is empty.");
        return false;
    }

    double val = 0.0;
    if (parseLocaleOrCScalar(trimmed, &val)) {
        if (out)
            *out = val;
        return true;
    }

    const QString normalized = normalizeExprDecimalCommas(trimmed);
    auto tryEval = [&](const QString &expr, double &res, QString *localErr) -> bool {
        try {
            MyParser parser;
            parser.SetExpr(expr);
            int nRes = 0;
            const double *vals = parser.Eval(nRes);
            if (nRes != 1 || !vals) {
                if (localErr)
                    *localErr = QObject::tr("Multiple comma-separated expressions are not allowed.");
                return false;
            }
            res = vals[0];
            if (!std::isfinite(res)) {
                if (localErr)
                    *localErr = QObject::tr("Expression evaluates to a non-finite value.");
                return false;
            }
            return true;
        } catch (mu::ParserError &e) {
            if (localErr)
                *localErr = formatMuParserError(e);
            return false;
        }
    };

    QString primaryErr;
    if (tryEval(normalized, val, &primaryErr)) {
        if (out)
            *out = val;
        return true;
    }
    if (normalized != trimmed) {
        double rawVal = 0.0;
        if (tryEval(trimmed, rawVal, nullptr)) {
            if (out)
                *out = rawVal;
            return true;
        }
    }
    if (errMsg)
        *errMsg = primaryErr;
    return false;
}

} // namespace

FitDialog::FitDialog(QWidget *parent, Qt::WindowFlags fl) : QDialog(parent, fl)
{
    registerFitDialogJapaneseStrings();
    setWindowTitle(tr("Nonlinear Curve Fit"));
    setObjectName(QStringLiteral("FitDialog"));
    setAccessibleName(tr("Nonlinear Curve Fit"));
    setSizeGripEnabled(true);
    setProperty("toriHasInternalScroll", true);
    setMinimumSize(680, 520);
    resize(840, 620);

    d_user_function_names = QStringList();
    d_user_functions = QStringList();
    d_user_function_params = QStringList();

    d_fitter = 0;
    d_graph = 0;

    tw = new QStackedWidget();

    initEditPage();
    initFitPage();
    initAdvancedPage();

    QVBoxLayout *vl = new QVBoxLayout();
    vl->setContentsMargins(8, 8, 8, 8);
    vl->setSpacing(4);
    initXFunctionHeaderBar(vl);
    vl->addWidget(tw);
    setLayout(vl);

    setBuiltInFunctionNames();
    setBuiltInFunctions();

    // C4-4: open on a model category (Peak Functions) instead of the parser function
    // list ("Basic"), so the first thing a user sees is something that can be fitted.
    categoryBox->setCurrentRow(4);
    funcBox->setCurrentRow(0);

    loadPlugins();
}

FitDialog::~FitDialog()
{
    clearPreviewCurve();
    if (d_fitter) {
        if (d_accept_depth > 0) {
            // FitDialog::accept() currently has d_fitter active on the call stack (e.g.
            // inside Filter::setDataCurve or Fit::fit modal QMessageBox); detach ownership
            // so the unwinding accept() guard deletes it once all Fit frames have returned.
            d_fitter = nullptr;
        } else {
            delete d_fitter;
            d_fitter = nullptr;
        }
    }
}

void FitDialog::initFitPage()
{
    gbTableInput = new QGroupBox(tr("Worksheet Input"));
    gbTableInput->setObjectName(QStringLiteral("fitTableInputGroup"));
    QGridLayout *glTbl = new QGridLayout(gbTableInput);
    glTbl->addWidget(new QLabel(tr("Table")), 0, 0);
    inputTableBox = new QComboBox();
    inputTableBox->setObjectName(QStringLiteral("fitInputTableBox"));
    inputTableBox->setAccessibleName(tr("Source Table"));
    glTbl->addWidget(inputTableBox, 0, 1, 1, 3);
    glTbl->addWidget(new QLabel(tr("X Column")), 1, 0);
    inputXColBox = new QComboBox();
    inputXColBox->setObjectName(QStringLiteral("fitInputXColBox"));
    inputXColBox->setAccessibleName(tr("X Column"));
    glTbl->addWidget(inputXColBox, 1, 1);
    glTbl->addWidget(new QLabel(tr("Y Column")), 1, 2);
    inputYColBox = new QComboBox();
    inputYColBox->setObjectName(QStringLiteral("fitInputYColBox"));
    inputYColBox->setAccessibleName(tr("Y Column"));
    glTbl->addWidget(inputYColBox, 1, 3);
    glTbl->addWidget(new QLabel(tr("From Row")), 2, 0);
    rowFromSpin = new QSpinBox();
    rowFromSpin->setObjectName(QStringLiteral("fitRowFromSpin"));
    rowFromSpin->setMinimum(1);
    glTbl->addWidget(rowFromSpin, 2, 1);
    glTbl->addWidget(new QLabel(tr("To Row")), 2, 2);
    rowToSpin = new QSpinBox();
    rowToSpin->setObjectName(QStringLiteral("fitRowToSpin"));
    rowToSpin->setMinimum(1);
    glTbl->addWidget(rowToSpin, 2, 3);
    gbTableInput->hide();

    QGridLayout *gl1 = new QGridLayout();
    lblCurveRow = new QLabel(tr("Curve"));
    gl1->addWidget(lblCurveRow, 0, 0);
    boxCurve = new QComboBox();
    boxCurve->setObjectName(QStringLiteral("fitCurveBox"));
    gl1->addWidget(boxCurve, 0, 1);
    gl1->addWidget(new QLabel(tr("Function")), 1, 0);
    lblFunction = new QLabel();
    gl1->addWidget(lblFunction, 1, 1);
    boxFunction = new QTextEdit();
    boxFunction->setObjectName(QStringLiteral("fitFormulaView"));
    boxFunction->setReadOnly(true);
    QPalette palette = boxFunction->palette();
    palette.setColor(QPalette::Active, QPalette::Base, Qt::lightGray);
    boxFunction->setPalette(palette);
    boxFunction->setMaximumHeight(42);
    gl1->addWidget(boxFunction, 2, 1);
    gl1->addWidget(new QLabel(tr("Initial guesses")), 3, 0);

    boxParams = new QTableWidget();
    boxParams->setObjectName(QStringLiteral("fitParamsTable"));
    boxParams->setAccessibleName(tr("Parameters"));
    boxParams->setMinimumHeight(150);
    boxParams->setColumnCount(5);
#if QT_VERSION >= 0x050000
    boxParams->horizontalHeader()->setSectionsClickable(false);
    boxParams->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    boxParams->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    boxParams->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    boxParams->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    boxParams->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    boxParams->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
#else
    boxParams->horizontalHeader()->setClickable(false);
    boxParams->horizontalHeader()->setResizeMode(0, QHeaderView::ResizeToContents);
    boxParams->horizontalHeader()->setResizeMode(1, QHeaderView::Stretch);
    boxParams->horizontalHeader()->setResizeMode(2, QHeaderView::ResizeToContents);
    boxParams->horizontalHeader()->setResizeMode(3, QHeaderView::Stretch);
    boxParams->horizontalHeader()->setResizeMode(4, QHeaderView::Stretch);
    boxParams->verticalHeader()->setResizeMode(QHeaderView::ResizeToContents);
#endif
    QStringList header = QStringList() << tr("Parameter") << tr("Value") << tr("Fixed")
                                       << tr("Lower") << tr("Upper");
    boxParams->setHorizontalHeaderLabels(header);
    boxParams->verticalHeader()->hide();
    gl1->addWidget(boxParams, 3, 1);
    gl1->setRowStretch(3, 1);

    gl1->addWidget(new QLabel(tr("Algorithm")), 4, 0);
    boxAlgorithm = new QComboBox();
    boxAlgorithm->setObjectName(QStringLiteral("fitAlgorithmBox"));
    boxAlgorithm->addItem(tr("Scaled Levenberg-Marquardt"));
    boxAlgorithm->addItem(tr("Unscaled Levenberg-Marquardt"));
    boxAlgorithm->addItem(tr("Nelder-Mead Simplex"));
    gl1->addWidget(boxAlgorithm, 4, 1);

    gl1->addWidget(new QLabel(tr("Color")), 5, 0);
    btnColor = new ColorButton();
    btnColor->setColor(QColor(Qt::red));
    gl1->addWidget(btnColor, 5, 1);

    gl1->addWidget(new QLabel(tr("Linear Constraints")), 6, 0);
    boxLinearConstraints = new QLineEdit();
    boxLinearConstraints->setObjectName(QStringLiteral("fitLinearConstraintsEdit"));
    boxLinearConstraints->setPlaceholderText(tr("e.g. w1=w2; A2=0.5*A1"));
    boxLinearConstraints->setToolTip(
            tr("Optional semicolon-separated linear equality constraints (e.g. w1=w2; A2=0.5*A1)"));
    gl1->addWidget(boxLinearConstraints, 6, 1);

    QGroupBox *gb1 = new QGroupBox();
    gb1->setLayout(gl1);

    QGridLayout *gl2 = new QGridLayout();
    gl2->addWidget(new QLabel(tr("From x=")), 0, 0);
    boxFrom = new QLineEdit();
    boxFrom->setObjectName(QStringLiteral("fitFromEdit"));
    gl2->addWidget(boxFrom, 0, 1);
    gl2->addWidget(new QLabel(tr("To x=")), 1, 0);
    boxTo = new QLineEdit();
    boxTo->setObjectName(QStringLiteral("fitToEdit"));
    gl2->addWidget(boxTo, 1, 1);
    btnSelectRange = new QPushButton(tr("Select Range on &Graph"));
    btnSelectRange->setObjectName(QStringLiteral("fitSelectRangeButton"));
    btnSelectRange->setToolTip(
            tr("Activate range selectors on the graph to pick From/To x interactively"));
    gl2->addWidget(btnSelectRange, 2, 0, 1, 2);
    QGroupBox *gb2 = new QGroupBox();
    gb2->setLayout(gl2);

    QGridLayout *gl3 = new QGridLayout();
    gl3->addWidget(new QLabel(tr("Iterations")), 0, 0);
    boxPoints = new QSpinBox();
    boxPoints->setRange(10, 10000);
    boxPoints->setSingleStep(50);
    boxPoints->setValue(1000);
    gl3->addWidget(boxPoints, 0, 1);
    gl3->addWidget(new QLabel(tr("Tolerance")), 1, 0);
    boxTolerance = new QLineEdit("1e-6");
    gl3->addWidget(boxTolerance, 1, 1);
    QGroupBox *gb3 = new QGroupBox();
    gb3->setLayout(gl3);

    QHBoxLayout *hbox1 = new QHBoxLayout();
    hbox1->addWidget(gb2);
    hbox1->addWidget(gb3);

    QGridLayout *gl4 = new QGridLayout();
    gl4->addWidget(new QLabel(tr("Weighting / Y Error")), 0, 0);
    boxYErrorSource = new QComboBox();
    boxYErrorSource->setObjectName(QStringLiteral("fitYErrorSourceBox"));
    boxYErrorSource->setAccessibleName(tr("Weighting / Y Error"));
    boxYErrorSource->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    boxYErrorSource->addItem(tr("No Weighting (Errors Unknown)"));
    boxYErrorSource->addItem(tr("Instrumental (Associated Y Error)"));
    boxYErrorSource->addItem(tr("Statistical (Poisson 1/|Y|)"));
    boxYErrorSource->addItem(tr("Instrumental (Arbitrary Column)"));
    boxYErrorSource->addItem(tr("Direct Weighting (w = col)"));
    boxYErrorSource->addItem(tr("Proportional (w = 1/Y^2)"));
    boxYErrorSource->addItem(tr("Variance (w = 1/s^2 col)"));
    gl4->addWidget(boxYErrorSource, 0, 1, 1, 2);

    tableNamesBox = new QComboBox();
    tableNamesBox->setObjectName(QStringLiteral("fitErrorTableBox"));
    tableNamesBox->setAccessibleName(tr("Error Table"));
    tableNamesBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    tableNamesBox->setMinimumContentsLength(22);
    tableNamesBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    tableNamesBox->setEnabled(false);
    gl4->addWidget(tableNamesBox, 1, 1);

    colNamesBox = new QComboBox();
    colNamesBox->setObjectName(QStringLiteral("fitErrorColBox"));
    colNamesBox->setAccessibleName(tr("Error Column"));
    colNamesBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    colNamesBox->setMinimumContentsLength(12);
    colNamesBox->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    colNamesBox->setEnabled(false);
    gl4->addWidget(colNamesBox, 1, 2);
    gl4->setColumnStretch(1, 2);
    gl4->setColumnStretch(2, 1);

    QGroupBox *gb4 = new QGroupBox();
    gb4->setLayout(gl4);

    QHBoxLayout *hboxActionsTop = new QHBoxLayout();
    hboxActionsTop->setSpacing(6);
    buttonEdit = new QPushButton(tr("<< &Edit function"));
    hboxActionsTop->addWidget(buttonEdit);
    btnDeleteFitCurves = new QPushButton(tr("&Delete Fit Curves"));
    hboxActionsTop->addWidget(btnDeleteFitCurves);
    btnBootstrapCI = new QPushButton(tr("&Bootstrap CI..."));
    btnBootstrapCI->setObjectName(QStringLiteral("fitBootstrapButton"));
    btnBootstrapCI->setAccessibleName(tr("Bootstrap CI..."));
    hboxActionsTop->addWidget(btnBootstrapCI);
    buttonAdvanced = new QPushButton(tr("Custom &Output >>"));
    hboxActionsTop->addWidget(buttonAdvanced);
    hboxActionsTop->addStretch();

    QHBoxLayout *hboxActionsBottom = new QHBoxLayout();
    hboxActionsBottom->setSpacing(6);
    lblFitStatus = new QLabel(tr("Parameters initialized"));
    lblFitStatus->setObjectName(QStringLiteral("fitStatusLabel"));
    hboxActionsBottom->addWidget(lblFitStatus);
    hboxActionsBottom->addStretch();
    btnAutoGuess = new QPushButton(tr("Auto &Guess"));
    btnAutoGuess->setObjectName(QStringLiteral("fitAutoGuessButton"));
    btnAutoGuess->setAccessibleName(tr("Auto Guess"));
    hboxActionsBottom->addWidget(btnAutoGuess);
    btnOneIter = new QPushButton(tr("&1 Iteration"));
    btnOneIter->setObjectName(QStringLiteral("fitOneIterButton"));
    btnOneIter->setAccessibleName(tr("1 Iteration"));
    hboxActionsBottom->addWidget(btnOneIter);
    buttonOk = new QPushButton(tr("&Fit until Converged"));
    buttonOk->setObjectName(QStringLiteral("fitConvergeButton"));
    buttonOk->setAccessibleName(tr("Fit until Converged"));
    buttonOk->setDefault(true);
    hboxActionsBottom->addWidget(buttonOk);
    buttonCancel1 = new QPushButton(tr("&Close"));
    buttonCancel1->setObjectName(QStringLiteral("fitCloseButton"));
    hboxActionsBottom->addWidget(buttonCancel1);

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(this->parent());
    QGridLayout *gridBands = new QGridLayout();
    gridBands->setHorizontalSpacing(12);
    gridBands->setVerticalSpacing(4);
    chkLivePreview = new QCheckBox(tr("Live Preview"));
    chkLivePreview->setToolTip(
            tr("Render a live dashed initial-guess curve on the graph as parameters change"));
    confBandBox = new QCheckBox(tr("95% Confidence Band"));
    confBandBox->setObjectName(QStringLiteral("fitConfBandCheck"));
    confBandBox->setAccessibleName(tr("95% Confidence Band"));
    predBandBox = new QCheckBox(tr("95% Prediction Band"));
    predBandBox->setObjectName(QStringLiteral("fitPredBandCheck"));
    predBandBox->setAccessibleName(tr("95% Prediction Band"));
    summaryOnGraphBox = new QCheckBox(tr("Show Fit Results Box on Graph"));
    summaryOnGraphBox->setChecked(app ? app->pasteFitResultsToPlot : false);
    chkPlotFitCurve = new QCheckBox(tr("Plot Fit Curve"));
    chkPlotFitCurve->setObjectName(QStringLiteral("fitPlotCurveCheck"));
    chkPlotFitCurve->setChecked(true);
    chkAddResultSheet = new QCheckBox(tr("Report Sheet in Workbook"));
    chkAddResultSheet->setObjectName(QStringLiteral("fitReportSheetCheck"));
    chkAddResultSheet->setChecked(true);
    gridBands->addWidget(chkLivePreview, 0, 0);
    gridBands->addWidget(confBandBox, 0, 1);
    gridBands->addWidget(predBandBox, 0, 2);
    gridBands->addWidget(summaryOnGraphBox, 1, 0);
    gridBands->addWidget(chkPlotFitCurve, 1, 1);
    gridBands->addWidget(chkAddResultSheet, 1, 2);
    gridBands->setColumnStretch(3, 1);
    QGroupBox *gbBands = new QGroupBox(tr("Bands && Diagnostics"));
    gbBands->setLayout(gridBands);

    QWidget *fitBody = new QWidget();
    QVBoxLayout *fitBodyLayout = new QVBoxLayout(fitBody);
    fitBodyLayout->setContentsMargins(0, 0, 4, 0);
    fitBodyLayout->setSpacing(6);
    fitBodyLayout->addWidget(gbTableInput);
    fitBodyLayout->addWidget(gb1, 1);
    fitBodyLayout->addLayout(hbox1);
    fitBodyLayout->addWidget(gb4);
    fitBodyLayout->addWidget(gbBands);

    QScrollArea *fitScroll = new QScrollArea();
    fitScroll->setFocusPolicy(Qt::NoFocus);
    fitScroll->setFrameShape(QFrame::NoFrame);
    fitScroll->setWidgetResizable(true);
    fitScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    fitScroll->setMinimumHeight(180);
    fitScroll->setWidget(fitBody);

    QVBoxLayout *vbox1 = new QVBoxLayout();
    vbox1->setContentsMargins(2, 2, 2, 2);
    vbox1->setSpacing(6);
    vbox1->addWidget(fitScroll, 1);
    vbox1->addLayout(hboxActionsTop);
    vbox1->addLayout(hboxActionsBottom);

    fitPage = new QWidget();
    fitPage->setLayout(vbox1);
    tw->addWidget(fitPage);

    connect(boxCurve, SIGNAL(activated(const QString &)), this,
            SLOT(activateCurve(const QString &)));
    connect(inputTableBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &FitDialog::onInputTableChanged);
    connect(inputXColBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &FitDialog::onInputColumnOrRowChanged);
    connect(inputYColBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &FitDialog::onInputColumnOrRowChanged);
    connect(rowFromSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            &FitDialog::onInputColumnOrRowChanged);
    connect(rowToSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            &FitDialog::onInputColumnOrRowChanged);
    connect(btnAutoGuess, &QPushButton::clicked, this, &FitDialog::autoGuessInitialValues);
    connect(btnOneIter, &QPushButton::clicked, this, &FitDialog::fitOneIteration);
    connect(buttonOk, SIGNAL(clicked()), this, SLOT(accept()));
    connect(btnBootstrapCI, SIGNAL(clicked()), this, SLOT(showBootstrapDialog()));
    connect(buttonCancel1, SIGNAL(clicked()), this, SLOT(close()));
    connect(btnSelectRange, SIGNAL(clicked()), this, SLOT(selectRangeOnGraph()));
    connect(buttonEdit, SIGNAL(clicked()), this, SLOT(showEditPage()));
    connect(btnDeleteFitCurves, SIGNAL(clicked()), this, SLOT(deleteFitCurves()));
    connect(boxYErrorSource, SIGNAL(activated(int)), this, SLOT(yErrorSourceChanged(int)));
    connect(buttonAdvanced, SIGNAL(clicked()), this, SLOT(showAdvancedPage()));
    connect(tableNamesBox, SIGNAL(activated(int)), this, SLOT(selectSrcTable(int)));
    connect(chkLivePreview, SIGNAL(toggled(bool)), this, SLOT(updateLivePreview()));
    connect(boxParams, SIGNAL(cellChanged(int, int)), this, SLOT(updateLivePreview()));
    connect(boxFrom, SIGNAL(editingFinished()), this, SLOT(updateLivePreview()));
    connect(boxTo, SIGNAL(editingFinished()), this, SLOT(updateLivePreview()));
    connect(boxLinearConstraints, SIGNAL(textChanged(const QString &)), this,
            SLOT(updateLivePreview()));

    setFocusProxy(boxFunction);
}

void FitDialog::initEditPage()
{
    QGridLayout *gl1 = new QGridLayout();
    gl1->addWidget(new QLabel(tr("Category")), 0, 0);
    gl1->addWidget(new QLabel(tr("Function")), 0, 1);
    gl1->addWidget(new QLabel(tr("Expression")), 0, 2);

    registerFitDialogJapaneseStrings();
    // Model search: type part of a model name or description and jump to it in its category.
    QHBoxLayout *searchRow = new QHBoxLayout();
    searchRow->addWidget(new QLabel(tr("Search models:")));
    modelSearchBox = new QLineEdit();
    modelSearchBox->setObjectName(QStringLiteral("fitModelSearchBox"));
    modelSearchBox->setPlaceholderText(
            tr("Type part of a name or description (e.g. gauss, voigt, arrhenius)"));
    modelSearchBox->setClearButtonEnabled(true);
    {
        QStringList entries;
        for (const QString &mName : NonLinearFit::builtInModelNames()) {
            if (isRedundantBuiltInModel(mName))
                continue;
            const QString desc = NonLinearFit::builtInModelDescription(mName);
            const QString cat = NonLinearFit::builtInModelCategory(mName);
            QString entry = mName;
            if (!desc.isEmpty())
                entry += QStringLiteral(" \u2014 ") + tr(desc.toUtf8().constData());
            if (!cat.isEmpty())
                entry += QStringLiteral(" [") + tr(cat.toUtf8().constData()) + QStringLiteral("]");
            entries << entry;
        }
        QCompleter *completer = new QCompleter(entries, modelSearchBox);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setFilterMode(Qt::MatchContains);
        completer->setMaxVisibleItems(15);
        modelSearchBox->setCompleter(completer);
        connect(completer, QOverload<const QString &>::of(&QCompleter::activated), this,
                &FitDialog::jumpToModel);
    }
    modelSearchBox->installEventFilter(new ModelSearchReturnFilter(modelSearchBox));
    connect(modelSearchBox, &QLineEdit::returnPressed, this, [this]() {
        if (!modelSearchBox || modelSearchBox->text().trimmed().isEmpty())
            return;
        QCompleter *c = modelSearchBox->completer();
        if (c && c->popup() && c->popup()->isVisible())
            c->popup()->hide();
        // The name of a model wins over the first entry that only mentions the text.
        if (jumpToModel(modelSearchBox->text()))
            return;
        if (c && c->completionCount() > 0) {
            c->setCurrentRow(0);
            jumpToModel(c->currentCompletion());
        }
    });
    searchRow->addWidget(modelSearchBox, 1);

    // F11: the models fitted most recently, next to the search box (stored in QSettings)
    searchRow->addSpacing(8);
    searchRow->addWidget(new QLabel(tr("Recently used:")));
    recentModelBox = new QComboBox();
    recentModelBox->setObjectName(QStringLiteral("fitRecentModelsBox"));
    recentModelBox->setToolTip(tr("Models you fitted recently (up to 8)"));
    recentModelBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    recentModelBox->setMinimumContentsLength(14);
    connect(recentModelBox, QOverload<int>::of(&QComboBox::activated), this, [this](int idx) {
        if (idx <= 0 || !recentModelBox)
            return;
        const QString name = recentModelBox->itemData(idx).toString();
        recentModelBox->setCurrentIndex(0);
        selectRecentModel(name);
    });
    searchRow->addWidget(recentModelBox);
    refreshRecentModelsBox();

    categoryBox = new QListWidget();
    categoryBox->setObjectName(QStringLiteral("fitCategoryList"));
    categoryBox->addItem(tr("User defined"));
    categoryBox->addItem(tr("Built-in"));
    categoryBox->addItem(tr("Basic"));
    categoryBox->addItem(tr("Plugins"));
    categoryBox->addItem(tr("Peak Functions"));
    categoryBox->addItem(tr("Exponential"));
    categoryBox->addItem(tr("Sigmoidal / Growth"));
    categoryBox->addItem(tr("Materials / Metallurgy / Physics"));
    categoryBox->addItem(tr("Waveform / Periodic"));
    categoryBox->addItem(tr("Power / Logarithmic / Rational / Polynomial"));
    categoryBox->setMinimumHeight(105);

    gl1->addWidget(categoryBox, 1, 0);
    funcBox = new QListWidget();
    funcBox->setObjectName(QStringLiteral("fitFunctionList"));
    funcBox->setMinimumHeight(105);
    gl1->addWidget(funcBox, 1, 1);
    explainBox = new QTextEdit();
    explainBox->setObjectName(QStringLiteral("fitExpressionView"));
    explainBox->setReadOnly(true);
    explainBox->setMinimumHeight(105);
    gl1->addWidget(explainBox, 1, 2);
    gl1->setRowStretch(1, 1);

    boxUseBuiltIn = new QCheckBox();
    boxUseBuiltIn->setText(tr("Fit with &built-in function"));
    boxUseBuiltIn->hide();

    QHBoxLayout *hbox1 = new QHBoxLayout();
    hbox1->addWidget(boxUseBuiltIn);
    hbox1->addStretch();

    polynomOrderLabel = new QLabel(tr("Polynomial Order"));
    polynomOrderLabel->hide();
    hbox1->addWidget(polynomOrderLabel);

    polynomOrderBox = new QSpinBox();
    polynomOrderBox->setObjectName(QStringLiteral("fitPolynomOrderSpin"));
    polynomOrderBox->setMinimum(1);
    polynomOrderBox->setValue(1);
    polynomOrderBox->hide();
    connect(polynomOrderBox, SIGNAL(valueChanged(int)), this, SLOT(showExpression(int)));
    hbox1->addWidget(polynomOrderBox);

    buttonPlugins = new QPushButton(tr("&Choose plugins folder..."));
    hbox1->addWidget(buttonPlugins);
    buttonPlugins->hide();

    buttonClearUsrList = new QPushButton(tr("Clear user &list"));
    hbox1->addWidget(buttonClearUsrList);
    buttonClearUsrList->hide();

    QGridLayout *gl2 = new QGridLayout();
    gl2->addWidget(new QLabel(tr("Name")), 0, 0);
    boxName = new QLineEdit(tr("user1"));
    boxName->setObjectName(QStringLiteral("fitUserNameEdit"));
    gl2->addWidget(boxName, 0, 1);
    btnAddFunc = new QPushButton(tr("&Save"));
    gl2->addWidget(btnAddFunc, 0, 2);
    gl2->addWidget(new QLabel(tr("Parameters")), 1, 0);
    boxParam = new QLineEdit("a, b");
    boxParam->setObjectName(QStringLiteral("fitUserParametersEdit"));
    gl2->addWidget(boxParam, 1, 1);
    btnDelFunc = new QPushButton(tr("&Remove"));
    gl2->addWidget(btnDelFunc, 1, 2);

    QGroupBox *gb = new QGroupBox();
    gb->setLayout(gl2);

    editBox = new QTextEdit();
    editBox->setObjectName(QStringLiteral("fitUserFormulaEdit"));
    editBox->setAcceptRichText(false);
    editBox->setMinimumHeight(64);
    editBox->setFocus();

    QVBoxLayout *vbox1 = new QVBoxLayout();
    btnAddTxt = new QPushButton(tr("Add &expression"));
    vbox1->addWidget(btnAddTxt);
    btnAddName = new QPushButton(tr("Add &name"));
    vbox1->addWidget(btnAddName);
    buttonClear = new QPushButton(tr("Rese&t"));
    vbox1->addWidget(buttonClear);
    vbox1->addStretch();

    QHBoxLayout *hbox2 = new QHBoxLayout();
    hbox2->addWidget(editBox, 1);
    hbox2->addLayout(vbox1);

    customEditPane = new QWidget();
    QVBoxLayout *customEditLayout = new QVBoxLayout(customEditPane);
    customEditLayout->setContentsMargins(0, 0, 0, 0);
    customEditLayout->setSpacing(6);
    customEditLayout->addWidget(gb);
    customEditLayout->addLayout(hbox2);

    QWidget *editBody = new QWidget();
    QVBoxLayout *editBodyLayout = new QVBoxLayout(editBody);
    editBodyLayout->setContentsMargins(0, 0, 4, 0);
    editBodyLayout->setSpacing(6);
    editBodyLayout->addLayout(searchRow);
    editBodyLayout->addLayout(gl1, 1);
    editBodyLayout->addLayout(hbox1);
    editBodyLayout->addWidget(customEditPane);

    QScrollArea *editScroll = new QScrollArea();
    editScroll->setFocusPolicy(Qt::NoFocus);
    editScroll->setFrameShape(QFrame::NoFrame);
    editScroll->setWidgetResizable(true);
    editScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    editScroll->setMinimumHeight(160);
    editScroll->setWidget(editBody);

    QHBoxLayout *editBottomBar = new QHBoxLayout();
    editBottomBar->setSpacing(8);
    editBottomBar->addStretch();
    btnContinue = new QPushButton(tr("Next (Parameters && Fit) >>"));
    btnContinue->setAutoDefault(false);
    btnContinue->setDefault(true);
    editBottomBar->addWidget(btnContinue);
    buttonCancel2 = new QPushButton(tr("&Close"));
    editBottomBar->addWidget(buttonCancel2);

    QVBoxLayout *vbox2 = new QVBoxLayout();
    vbox2->setContentsMargins(2, 2, 2, 2);
    vbox2->setSpacing(6);
    vbox2->addWidget(editScroll, 1);
    vbox2->addLayout(editBottomBar);

    editPage = new QWidget();
    editPage->setLayout(vbox2);
    tw->addWidget(editPage);

    connect(buttonPlugins, SIGNAL(clicked()), this, SLOT(choosePluginsFolder()));
    connect(buttonClear, SIGNAL(clicked()), this, SLOT(resetFunction()));
    connect(buttonClearUsrList, SIGNAL(clicked()), this, SLOT(clearUserFunctions()));
    connect(categoryBox, SIGNAL(currentRowChanged(int)), this, SLOT(showFunctionsList(int)));
    connect(funcBox, SIGNAL(currentRowChanged(int)), this, SLOT(showExpression(int)));
    connect(boxUseBuiltIn, SIGNAL(toggled(bool)), this, SLOT(setFunction(bool)));
    connect(btnAddName, SIGNAL(clicked()), this, SLOT(pasteFunctionName()));
    connect(btnAddTxt, SIGNAL(clicked()), this, SLOT(pasteExpression()));
    connect(btnContinue, SIGNAL(clicked()), this, SLOT(showFitPage()));
    connect(btnAddFunc, SIGNAL(clicked()), this, SLOT(saveUserFunction()));
    connect(btnDelFunc, SIGNAL(clicked()), this, SLOT(removeUserFunction()));
    connect(buttonCancel2, SIGNAL(clicked()), this, SLOT(close()));
}

void FitDialog::initAdvancedPage()
{
    ApplicationWindow *app = (ApplicationWindow *)this->parent();

    generatePointsBtn = new QRadioButton(tr("&Uniform X Function"));
    generatePointsBtn->setChecked(app->generateUniformFitPoints);
    connect(generatePointsBtn, SIGNAL(clicked()), this, SLOT(enableApplyChanges()));

    QGridLayout *gl1 = new QGridLayout();
    gl1->addWidget(generatePointsBtn, 0, 0);

    lblPoints = new QLabel(tr("Points"));

    generatePointsBox = new QSpinBox();
    generatePointsBox->setObjectName(QStringLiteral("fitCurvePointsSpin"));
    generatePointsBox->setRange(2, 1000000);
    generatePointsBox->setSingleStep(10);
    generatePointsBox->setValue(app->fitPoints);
    connect(generatePointsBox, SIGNAL(valueChanged(int)), this, SLOT(enableApplyChanges(int)));
    showPointsBox(!app->generateUniformFitPoints);

    QHBoxLayout *hb = new QHBoxLayout();
    hb->addStretch();
    hb->addWidget(lblPoints);
    hb->addWidget(generatePointsBox);
    gl1->addLayout(hb, 0, 1);

    samePointsBtn = new QRadioButton(tr("Same X as Fitting &Data"));
    samePointsBtn->setObjectName(QStringLiteral("fitSameXRadio"));
    gl1->addWidget(samePointsBtn, 1, 0);
    samePointsBtn->setChecked(!app->generateUniformFitPoints);
    connect(samePointsBtn, SIGNAL(clicked()), this, SLOT(enableApplyChanges()));

    QGroupBox *gb1 = new QGroupBox(tr("Generated Fit Curve"));
    gb1->setLayout(gl1);

    QGridLayout *gl2 = new QGridLayout();
    gl2->addWidget(new QLabel(tr("Significant Digits")), 0, 1);
    boxPrecision = new QSpinBox();
    boxPrecision->setRange(1, 15);
    boxPrecision->setValue(qBound(1, app->fit_output_precision, 15));
    connect(boxPrecision, SIGNAL(valueChanged(int)), this, SLOT(enableApplyChanges(int)));
    gl2->addWidget(boxPrecision, 0, 2);
    btnParamTable = new QPushButton(tr("Parameters &Table"));
    gl2->addWidget(btnParamTable, 1, 0);
    gl2->addWidget(new QLabel(tr("Name: ")), 1, 1);
    paramTableName = new QLineEdit(tr("Parameters"));
    gl2->addWidget(paramTableName, 1, 2);
    btnCovMatrix = new QPushButton(tr("Covariance &Matrix"));
    gl2->addWidget(btnCovMatrix, 2, 0);
    gl2->addWidget(new QLabel(tr("Name: ")), 2, 1);
    covMatrixName = new QLineEdit(tr("CovMatrix"));
    gl2->addWidget(covMatrixName, 2, 2);
    btnResidualPlot = new QPushButton(tr("&Residual Plot"));
    btnResidualPlot->setToolTip(
            tr("Create residual table (with Leverage & Cook's Distance) and residual plot window"));
    gl2->addWidget(btnResidualPlot, 3, 0, 1, 3);

    scaleErrorsBox = new QCheckBox(tr("Scale Errors with sqrt(Chi^2/doF)"));
    scaleErrorsBox->setObjectName(QStringLiteral("fitScaleErrorsCheck"));
    scaleErrorsBox->setChecked(app->fit_scale_errors);
    connect(scaleErrorsBox, SIGNAL(stateChanged(int)), this, SLOT(enableApplyChanges(int)));

    QGroupBox *gb2 = new QGroupBox(tr("Parameters Output"));
    gb2->setLayout(gl2);

    logBox = new QCheckBox(tr("&Write Parameters to Result Log"));
    logBox->setChecked(app->writeFitResultsToLog);
    connect(logBox, SIGNAL(stateChanged(int)), this, SLOT(enableApplyChanges(int)));

    QHBoxLayout *hbox1 = new QHBoxLayout();

    btnBack = new QPushButton(tr("<< &Fit"));
    connect(btnBack, &QPushButton::clicked, this, [this]() {
        applyChanges();
        tw->setCurrentWidget(fitPage);
    });
    hbox1->addWidget(btnBack);

    btnApply = new QPushButton(tr("&Apply"));
    btnApply->setEnabled(false);
    connect(btnApply, SIGNAL(clicked()), this, SLOT(applyChanges()));
    hbox1->addWidget(btnApply);

    buttonCancel3 = new QPushButton(tr("&Close"));
    hbox1->addWidget(buttonCancel3);
    hbox1->addStretch();

    QWidget *advBody = new QWidget();
    QVBoxLayout *advBodyLayout = new QVBoxLayout(advBody);
    advBodyLayout->setContentsMargins(0, 0, 4, 0);
    advBodyLayout->setSpacing(6);
    advBodyLayout->addWidget(gb1);
    advBodyLayout->addWidget(gb2);
    advBodyLayout->addWidget(scaleErrorsBox);
    advBodyLayout->addWidget(logBox);
    advBodyLayout->addStretch();

    QScrollArea *advScroll = new QScrollArea();
    advScroll->setFocusPolicy(Qt::NoFocus);
    advScroll->setFrameShape(QFrame::NoFrame);
    advScroll->setWidgetResizable(true);
    advScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    advScroll->setMinimumHeight(160);
    advScroll->setWidget(advBody);

    QVBoxLayout *vbox1 = new QVBoxLayout();
    vbox1->setContentsMargins(2, 2, 2, 2);
    vbox1->setSpacing(6);
    vbox1->addWidget(advScroll, 1);
    vbox1->addLayout(hbox1);

    advancedPage = new QWidget();
    advancedPage->setLayout(vbox1);
    tw->addWidget(advancedPage);

    connect(btnParamTable, SIGNAL(clicked()), this, SLOT(showParametersTable()));
    connect(btnCovMatrix, SIGNAL(clicked()), this, SLOT(showCovarianceMatrix()));
    connect(btnResidualPlot, SIGNAL(clicked()), this, SLOT(showResidualPlot()));
    connect(samePointsBtn, SIGNAL(toggled(bool)), this, SLOT(showPointsBox(bool)));
    connect(generatePointsBtn, SIGNAL(toggled(bool)), this, SLOT(showPointsBox(bool)));
    connect(buttonCancel3, SIGNAL(clicked()), this, SLOT(close()));
}

void FitDialog::applyChanges()
{
    ApplicationWindow *app = (ApplicationWindow *)this->parent();
    app->fit_output_precision = boxPrecision->value();
    if (summaryOnGraphBox)
        app->pasteFitResultsToPlot = summaryOnGraphBox->isChecked();
    app->writeFitResultsToLog = logBox->isChecked();
    app->fitPoints = generatePointsBox->value();
    app->generateUniformFitPoints = generatePointsBtn->isChecked();
    app->fit_scale_errors = scaleErrorsBox->isChecked();
    app->saveSettings();
    btnApply->setEnabled(false);
}

void FitDialog::showParametersTable()
{
    QString tableName = paramTableName->text();
    if (tableName.isEmpty()) {
        SafeModal::critical(parentWidget(), tr("Error"),
                            tr("Please enter a valid name for the parameters table."));
        return;
    }

    if (!d_fitter) {
        SafeModal::critical(parentWidget(), tr("Error"),
                            tr("Please perform a fit first and try again."));
        return;
    }

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(this->parent());
    if (!app)
        return;
    tableName = app->generateUniqueName(tableName, false);
    markStaticResult(d_fitter->parametersTable(tableName));
}

void FitDialog::markStaticResult(Table *result)
{
    if (auto *app = qobject_cast<ApplicationWindow *>(parent())) {
        RecalcManager::instance(app)->markStaticResultTable(
                d_graph ? RecalcManager::sourceTableForCurve(d_graph, d_fitter->sourceDatasetLabel())
                        : d_source_table.data(),
                result, QString());
    }
}

void FitDialog::showCovarianceMatrix()
{
    QString matrixName = covMatrixName->text();
    if (matrixName.isEmpty()) {
        SafeModal::critical(parentWidget(), tr("Error"),
                            tr("Please enter a valid name for the covariance matrix."));
        return;
    }

    if (!d_fitter) {
        SafeModal::critical(parentWidget(), tr("Error"),
                            tr("Please perform a fit first and try again."));
        return;
    }

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(this->parent());
    if (!app)
        return;
    matrixName = app->generateUniqueName(matrixName, false);
    d_fitter->covarianceMatrix(matrixName);
}

void FitDialog::showResidualPlot()
{
    if (!d_fitter) {
        SafeModal::critical(parentWidget(), tr("Error"),
                            tr("Please perform a fit first and try again."));
        return;
    }
    MultiLayer *plot = d_fitter->createResidualPlotWindow();
    Graph *g = plot ? plot->activeGraph() : nullptr;
    if (auto *residuals = g ? dynamic_cast<DataCurve *>(g->curve(0)) : nullptr)
        markStaticResult(residuals->table());
}

void FitDialog::showBootstrapDialog()
{
    QPointer<FitDialog> self(this);
    if (!d_fitter) {
        accept();
        if (!self || !d_fitter)
            return;
    }

    QPointer<Fit> fitterGuard(d_fitter);
    SafeWidgetGuard<QDialog> dlg{ QPointer<QDialog>(new QDialog(parentWidget())) };
    if (!dlg.ptr)
        return;
    dlg.ptr->setWindowTitle(tr("Bootstrap / Monte Carlo Confidence Intervals"));
    dlg.ptr->setMinimumWidth(380);
    QFormLayout *fl = new QFormLayout(dlg.ptr);

    QSpinBox *samplesSpin = new QSpinBox(dlg.ptr);
    samplesSpin->setRange(20, 5000);
    samplesSpin->setSingleStep(50);
    samplesSpin->setValue(300);

    QDoubleSpinBox *confSpin = new QDoubleSpinBox(dlg.ptr);
    confSpin->setRange(50.0, 99.9);
    confSpin->setDecimals(1);
    confSpin->setSingleStep(1.0);
    confSpin->setSuffix(QStringLiteral("%"));
    confSpin->setValue(95.0);

    QComboBox *modeCombo = new QComboBox(dlg.ptr);
    modeCombo->addItem(tr("Residual Resampling (Homoscedastic / Weighted)"));
    modeCombo->addItem(tr("Wild Bootstrap (Heteroscedastic Rademacher)"));

    fl->addRow(tr("Bootstrap Replicates:"), samplesSpin);
    fl->addRow(tr("Confidence Level:"), confSpin);
    fl->addRow(tr("Resampling Mode:"), modeCombo);

    QDialogButtonBox *btns =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg.ptr);
    connect(btns, &QDialogButtonBox::accepted, dlg.ptr.data(), &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, dlg.ptr.data(), &QDialog::reject);
    fl->addRow(btns);

    if (dlg.ptr->exec() != QDialog::Accepted || !dlg.ptr || !self || !fitterGuard || !d_fitter)
        return;

    const int nSamples = samplesSpin->value();
    const double confPct = confSpin->value();
    const int bootMode = modeCombo->currentIndex();

    QApplication::setOverrideCursor(Qt::WaitCursor);
    Fit::BootstrapResult boot = d_fitter->runBootstrapCI(nSamples, confPct / 100.0, bootMode);
    QApplication::restoreOverrideCursor();

    if (!self)
        return;

    if (!boot.valid) {
        SafeModal::warning(parentWidget(), tr("Bootstrap Confidence Intervals"),
                           tr("Bootstrap resampling failed to converge on enough replicates."));
        return;
    }

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(this->parent());
    const int prec = qMax(1, boxPrecision ? boxPrecision->value() : 6);
    const QString bootDatasetLabel = boxCurve && d_graph ? boxCurve->currentText()
                                                      : d_fitter->sourceDatasetLabel();
    if (app && app->writeFitResultsToLog) {
        QString msg = QString("[%1 - %2 (%3 %4, %5% CI)]\n")
                              .arg(tr("Bootstrap CI"), bootDatasetLabel,
                                   QString::number(boot.nSuccess), tr("replicates"),
                                   QLocale().toString(confPct, 'f', 1));
        for (int i = 0; i < boxParams->rowCount() && i < boot.meanParams.size(); ++i) {
            QString pName = boxParams->item(i, 0) ? boxParams->item(i, 0)->text()
                                                  : QString("p%1").arg(i + 1);
            msg += QString("  %1: %2 = %3, %4 = %5, CI = [%6, %7]\n")
                           .arg(pName, tr("Mean"), QLocale().toString(boot.meanParams[i], 'g', prec),
                                tr("SE"), QLocale().toString(boot.sdParams[i], 'g', prec),
                                QLocale().toString(boot.ciLow[i], 'g', prec),
                                QLocale().toString(boot.ciHigh[i], 'g', prec));
        }
        app->updateLog(msg);
    }

    // Always display bootstrap intervals directly to the user even if Results Log output is off.
    if (!ApplicationWindow::isNonInteractiveContext(this)) {
        SafeWidgetGuard<QDialog> resDlg{ QPointer<QDialog>(new QDialog(parentWidget())) };
        if (!resDlg.ptr)
            return;
        resDlg.ptr->setWindowTitle(tr("Bootstrap Confidence Intervals"));
        resDlg.ptr->setMinimumSize(460, 260);
        QVBoxLayout *rvl = new QVBoxLayout(resDlg.ptr);
        QLabel *hdr = new QLabel(
                tr("Curve: %1 | Successful replicates: %2 | Confidence level: %3%")
                        .arg(bootDatasetLabel, QString::number(boot.nSuccess),
                             QLocale().toString(confPct, 'f', 1)),
                resDlg.ptr);
        rvl->addWidget(hdr);

        const int nRows = qMin(boxParams->rowCount(), int(boot.meanParams.size()));
        QTableWidget *tbl = new QTableWidget(nRows, 5, resDlg.ptr);
        tbl->setHorizontalHeaderLabels(
                { tr("Parameter"), tr("Mean"), tr("SE"), tr("CI Low"), tr("CI High") });
        tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
        tbl->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        for (int i = 0; i < nRows; ++i) {
            const QString pName =
                    boxParams->item(i, 0) ? boxParams->item(i, 0)->text() : QString("p%1").arg(i + 1);
            tbl->setItem(i, 0, new QTableWidgetItem(pName));
            tbl->setItem(i, 1, new QTableWidgetItem(QLocale().toString(boot.meanParams[i], 'g', prec)));
            tbl->setItem(i, 2, new QTableWidgetItem(QLocale().toString(boot.sdParams[i], 'g', prec)));
            tbl->setItem(i, 3, new QTableWidgetItem(QLocale().toString(boot.ciLow[i], 'g', prec)));
            tbl->setItem(i, 4, new QTableWidgetItem(QLocale().toString(boot.ciHigh[i], 'g', prec)));
        }
        rvl->addWidget(tbl, 1);

        QDialogButtonBox *okBox = new QDialogButtonBox(QDialogButtonBox::Ok, resDlg.ptr);
        connect(okBox, &QDialogButtonBox::accepted, resDlg.ptr.data(), &QDialog::accept);
        rvl->addWidget(okBox);
        resDlg.ptr->exec();
        if (!self)
            return;
    }
}

void FitDialog::clearPreviewCurve()
{
    if (d_preview_curve) {
        d_preview_curve->detach();
        delete d_preview_curve;
        d_preview_curve = nullptr;
        if (d_graph && d_graph->plotWidget())
            d_graph->replot();
    }
}

void FitDialog::updateLivePreview()
{
    if (!chkLivePreview || !chkLivePreview->isChecked() || !d_graph || !d_graph->plotWidget()
        || !boxCurve || boxCurve->currentText().isEmpty()) {
        clearPreviewCurve();
        return;
    }

    const QString curveName = boxCurve->currentText();
    QwtPlotCurve *targetCurve = d_graph->curve(curveName);
    if (!targetCurve) {
        clearPreviewCurve();
        return;
    }

    const int rows = boxParams ? boxParams->rowCount() : 0;
    if (rows <= 0) {
        clearPreviewCurve();
        return;
    }

    QStringList paramNames;
    std::vector<double> initVals(static_cast<size_t>(rows), 1.0);
    for (int i = 0; i < rows; ++i) {
        if (!boxParams->item(i, 0) || !boxParams->item(i, 1)) {
            clearPreviewCurve();
            return;
        }
        paramNames << boxParams->item(i, 0)->text();
        const QString valTxt = boxParams->item(i, 1)->text().trimmed();
        if (valTxt.isEmpty()) {
            clearPreviewCurve();
            return;
        }
        double v = 0.0;
        if (!evalScalarExpr(valTxt, &v)) {
            clearPreviewCurve();
            return;
        }
        initVals[static_cast<size_t>(i)] = v;
    }

    QString formula = expandUserFunctions(boxFunction->toPlainText(), d_user_function_names,
                                          d_user_functions, paramNames);
    for (int i = 0; i < d_built_in_function_names.count() && i < d_built_in_functions.count(); ++i) {
        const QString &biName = d_built_in_function_names[i];
        if (biName.isEmpty() || paramNames.contains(biName))
            continue;
        QRegularExpression re(QStringLiteral("\\b") + QRegularExpression::escape(biName)
                              + QStringLiteral("\\b"));
        if (re.match(formula).hasMatch()) {
            formula.prepend(QString("%1=%2\n").arg(biName, d_built_in_functions[i]));
        }
    }
    if (formula.trimmed().isEmpty()) {
        clearPreviewCurve();
        return;
    }

    ApplicationWindow *app = dynamic_cast<ApplicationWindow *>(this->parent());
    if (!app)
        return;
    QPointer<FitDialog> self(this);

    NonLinearFit previewFit(app, d_graph);
    previewFit.setSilent(true);
    previewFit.setParametersList(paramNames);
    previewFit.setFormula(formula);

    double xStart = 0.0, xEnd = 0.0;
    const bool okFrom = boxFrom && evalScalarExpr(boxFrom->text(), &xStart);
    const bool okTo = boxTo && evalScalarExpr(boxTo->text(), &xEnd);

    const bool dataOk = (okFrom && okTo && xStart < xEnd)
                                ? previewFit.setDataFromCurve(curveName, xStart, xEnd)
                                : previewFit.setDataFromCurve(curveName);
    if (!self || !d_graph)
        return;
    if (!dataOk) {
        clearPreviewCurve();
        return;
    }

    for (int i = 0; i < rows; ++i) {
        previewFit.setInitialGuess(i, initVals[static_cast<size_t>(i)]);
        QCheckBox *cb = qobject_cast<QCheckBox *>(boxParams->cellWidget(i, 2));
        if (cb && cb->isChecked())
            previewFit.setParameterFixed(i, true);
    }
    if (boxLinearConstraints && !boxLinearConstraints->text().trimmed().isEmpty())
        previewFit.setLinearConstraintExpr(boxLinearConstraints->text().trimmed());

    std::vector<double> X, Y;
    const bool previewOk = previewFit.evaluatePreviewCurve(X, Y, 200);
    if (!self || !d_graph)
        return;
    if (!previewOk || X.size() < 2) {
        clearPreviewCurve();
        return;
    }

    if (!d_preview_curve) {
        d_preview_curve = new FitPreviewCurveItem(&d_preview_curve, tr("InitialGuessPreview"));
        d_preview_curve->attach(d_graph->plotWidget());
    }
    d_preview_curve->setAxis(targetCurve->xAxis(), targetCurve->yAxis());
    QColor previewCol = btnColor ? btnColor->color() : QColor(30, 100, 220);
    previewCol.setAlpha(200);
    d_preview_curve->setPen(QPen(previewCol, 2, Qt::DashLine));
    PlotCurve::toShown(targetCurve, X, Y);
    d_preview_curve->setData(X.data(), Y.data(), static_cast<int>(X.size()));
    d_graph->replot();
}

void FitDialog::showPointsBox(bool)
{
    if (generatePointsBtn->isChecked()) {
        lblPoints->show();
        generatePointsBox->show();
    } else {
        lblPoints->hide();
        generatePointsBox->hide();
    }
}

void FitDialog::setRangeBoundsExact(double lo, double hi)
{
    if (lo > hi)
        std::swap(lo, hi);
    d_exact_from = lo;
    d_exact_to = hi;
    const double span = std::abs(hi - lo);
    d_default_from_text = RecalcManager::formatNaturalRangeBound(lo, span);
    d_default_to_text = RecalcManager::formatNaturalRangeBound(hi, span);
    if (boxFrom)
        boxFrom->setText(d_default_from_text);
    if (boxTo)
        boxTo->setText(d_default_to_text);
}

bool FitDialog::resolveEffectiveRange(double *outFrom, double *outTo, QString *outErr) const
{
    double fromVal = 0.0;
    double toVal = 0.0;
    const QString fromTxt = boxFrom ? boxFrom->text().trimmed() : QString();
    const QString toTxt = boxTo ? boxTo->text().trimmed() : QString();
    if (!d_default_from_text.isEmpty() && fromTxt == d_default_from_text) {
        fromVal = d_exact_from;
    } else if (!evalScalarExpr(fromTxt.toLower(), &fromVal, outErr)) {
        return false;
    }
    if (!d_default_to_text.isEmpty() && toTxt == d_default_to_text) {
        toVal = d_exact_to;
    } else if (!evalScalarExpr(toTxt.toLower(), &toVal, outErr)) {
        return false;
    }
    if (outFrom)
        *outFrom = fromVal;
    if (outTo)
        *outTo = toVal;
    return true;
}

void FitDialog::updateTableModeUi()
{
    const bool tableMode = (d_graph == nullptr);
    if (gbTableInput)
        gbTableInput->setVisible(tableMode);
    if (lblCurveRow)
        lblCurveRow->setVisible(!tableMode);
    if (boxCurve)
        boxCurve->setVisible(!tableMode);
    if (btnSelectRange)
        btnSelectRange->setVisible(!tableMode);
    if (btnDeleteFitCurves)
        btnDeleteFitCurves->setEnabled(!tableMode);
    if (chkLivePreview)
        chkLivePreview->setEnabled(!tableMode);
    if (summaryOnGraphBox)
        summaryOnGraphBox->setEnabled(!tableMode);
}

void FitDialog::setGraph(Graph *g)
{
    if (!g)
        return;

    if (d_graph)
        disconnect(d_graph, nullptr, this, nullptr);

    d_graph = g;
    d_source_table = nullptr;
    d_result_box = nullptr;
    d_result_box_graph = nullptr;
    d_result_box_key = -1;
    updateTableModeUi();
    if (chkPlotFitCurve)
        chkPlotFitCurve->setChecked(true);
    boxCurve->clear();
    boxCurve->addItems(d_graph->analysableCurvesList());

    QString selectedCurve = g->selectedCurveTitle();
    if (!selectedCurve.isEmpty()) {
        int index = boxCurve->findText(selectedCurve);
        if (index >= 0)
            boxCurve->setCurrentIndex(index);
    }
    activateCurve(boxCurve->currentText());

    if (!d_graph)
        return;
    connect(d_graph, SIGNAL(closedGraph()), this, SLOT(close()));
    connect(d_graph, &QObject::destroyed, this, [this]() {
        d_graph = nullptr;
        close();
    });
    connect(d_graph, SIGNAL(dataRangeChanged()), this, SLOT(changeDataRange()));
}

void FitDialog::setSourceTable(Table *t)
{
    if (d_graph)
        disconnect(d_graph, nullptr, this, nullptr);
    d_graph = nullptr;
    d_source_table = t;
    updateTableModeUi();
    if (chkPlotFitCurve)
        chkPlotFitCurve->setChecked(false);
    if (chkAddResultSheet)
        chkAddResultSheet->setChecked(true);

    if (!inputTableBox)
        return;
    QSignalBlocker blk(inputTableBox);
    inputTableBox->clear();
    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(this->parent());
    QList<Table *> tables;
    if (app) {
        WorkbookManager *wm = WorkbookManager::instance(app);
        for (MyWidget *mw : app->windowsList()) {
            if (auto *tbl = qobject_cast<Table *>(mw)) {
                const bool inBook = wm && !wm->bookOf(tbl).isEmpty();
                if (!app->hidden(tbl) || tbl == t || inBook)
                    tables.append(tbl);
            }
        }
    }
    if (t && !tables.contains(t))
        tables.prepend(t);
    // Opened with neither a graph nor a worksheet: the input stays empty until the user picks a
    // worksheet, instead of silently taking the first table of the list (N1-09).
    if (!t) {
        inputTableBox->addItem(tr("(Select a worksheet)"), QVariant());
    }
    const int offset = inputTableBox->count();
    int selectIdx = t ? -1 : 0;
    for (int i = 0; i < tables.size(); ++i) {
        inputTableBox->addItem(tables[i]->objectName(),
                               QVariant::fromValue(QPointer<Table>(tables[i])));
        if (tables[i] == t)
            selectIdx = offset + i;
    }
    if (selectIdx < 0 && !tables.isEmpty())
        selectIdx = offset;
    if (selectIdx >= 0)
        inputTableBox->setCurrentIndex(selectIdx);
    onInputTableChanged(selectIdx);
}

void FitDialog::onInputTableChanged(int idx)
{
    Table *tbl = nullptr;
    if (inputTableBox && idx >= 0 && idx < inputTableBox->count())
        tbl = inputTableBox->itemData(idx).value<QPointer<Table>>().data();
    d_source_table = tbl;

    if (!inputXColBox || !inputYColBox || !rowFromSpin || !rowToSpin)
        return;
    QSignalBlocker bx(inputXColBox), by(inputYColBox), br1(rowFromSpin), br2(rowToSpin);
    inputXColBox->clear();
    inputYColBox->clear();
    if (!tbl) {
        rowFromSpin->setRange(1, 1);
        rowToSpin->setRange(1, 1);
        setRangeBoundsExact(0.0, 1.0);
        return;
    }

    int xIdx = -1;
    int yIdx = -1;
    const QStringList selectedNames = tbl->selectedColumns();
    for (int c = 0; c < tbl->numCols(); ++c) {
        const QString colName = tbl->colName(c);
        inputXColBox->addItem(colName);
        inputYColBox->addItem(colName);
        if (yIdx < 0 && tbl->colPlotDesignation(c) == SciDAVis::Y
            && (selectedNames.isEmpty() || selectedNames.contains(tbl->name() + "_" + colName)
                || selectedNames.contains(colName))) {
            yIdx = c;
        }
    }
    if (yIdx < 0) {
        for (int c = 0; c < tbl->numCols(); ++c) {
            if (tbl->colPlotDesignation(c) == SciDAVis::Y) {
                yIdx = c;
                break;
            }
        }
    }
    if (yIdx < 0 && inputYColBox->count() > 1)
        yIdx = 1;
    else if (yIdx < 0 && inputYColBox->count() > 0)
        yIdx = 0;

    // A-05: Select the paired X column immediately preceding Y (tbl->colX(yIdx)) before
    // falling back to the first X column in the worksheet.
    if (yIdx >= 0)
        xIdx = tbl->colX(yIdx);
    if (xIdx < 0) {
        for (int c = 0; c < tbl->numCols(); ++c) {
            if (tbl->colPlotDesignation(c) == SciDAVis::X) {
                xIdx = c;
                break;
            }
        }
    }
    if (xIdx < 0 && inputXColBox->count() > 0)
        xIdx = 0;

    if (xIdx >= 0)
        inputXColBox->setCurrentIndex(xIdx);
    if (yIdx >= 0)
        inputYColBox->setCurrentIndex(yIdx);

    const int nRows = qMax(1, tbl->numRows());
    rowFromSpin->setRange(1, nRows);
    rowToSpin->setRange(1, nRows);
    rowFromSpin->setValue(1);
    rowToSpin->setValue(nRows);
    onInputColumnOrRowChanged();
}

void FitDialog::onInputColumnOrRowChanged()
{
    if (d_graph || !d_source_table || !inputXColBox || !inputYColBox || !rowFromSpin || !rowToSpin)
        return;
    std::vector<double> xv, yv;
    std::vector<size_t> idx;
    const int r1 = qMax(0, rowFromSpin->value() - 1);
    const int r2 = qMax(r1, rowToSpin->value() - 1);
    const double negInf = -std::numeric_limits<double>::infinity();
    const double posInf = std::numeric_limits<double>::infinity();
    if (RecalcManager::readTableXYData(d_source_table, inputXColBox->currentText(),
                                       inputYColBox->currentText(), r1, r2, negInf, posInf, false,
                                       xv, yv, idx)
        && !xv.empty()) {
        auto mm = std::minmax_element(xv.cbegin(), xv.cend());
        setRangeBoundsExact(*mm.first, *mm.second);
    }
}

void FitDialog::activateCurve(const QString &curveName)
{
    if (!d_graph)
        return;
    QwtPlotCurve *c = d_graph->curve(curveName);
    if (!c)
        return;

    double start, end;
    d_graph->range(d_graph->curveIndex(curveName), start, end);
    setRangeBoundsExact(qMin(start, end), qMax(start, end));
    updateLivePreview();
}

namespace {
//! Position of the '=' in "name(x, a, b)=formula" (a name may contain '=' as well), or -1.
int definitionEqualSign(const QString &def, const QString &name)
{
    const int close = def.startsWith(name) ? def.indexOf(QLatin1Char(')'), name.size()) : -1;
    const int eq = (close >= 0) ? def.indexOf(QLatin1Char('='), close) : -1;
    return (eq >= 0 && def.midRef(close + 1, eq - close - 1).trimmed().isEmpty()) ? eq : -1;
}
}

void FitDialog::saveUserFunction()
{
    QPointer<FitDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    if (editBox->toPlainText().isEmpty()) {
        SafeModal::critical(msgParent.data(), tr("Input function error"),
                            tr("Please enter a valid function!"));
        if (!self)
            return;
        editBox->setFocus();
        return;
    } else if (boxName->text().isEmpty()) {
        SafeModal::critical(msgParent.data(), tr("Input function error"),
                            tr("Please enter a function name!"));
        if (!self)
            return;
        boxName->setFocus();
        return;
    } else if (boxParam->text().remove(QRegExp("[,;\\s]")).isEmpty()) {
        SafeModal::critical(msgParent.data(), tr("Input function error"),
                            tr("Please enter at least one parameter name!"));
        if (!self)
            return;
        boxParam->setFocus();
        return;
    }

    if (d_built_in_function_names.contains(boxName->text())) {
        SafeModal::critical(msgParent.data(), tr("Error: function name"),
                            "<p><b>" + boxName->text() + "</b>"
                                    + tr(" is a built-in function name"
                                         "<p>You must choose another name for your function!"));
        if (!self)
            return;
        editBox->setFocus();
        return;
    }
    QRegularExpression selfRe(QStringLiteral("\\b") + QRegularExpression::escape(boxName->text())
                              + QStringLiteral("\\b"));
    if (selfRe.match(editBox->toPlainText()).hasMatch()) {
        SafeModal::critical(msgParent.data(), tr("Input function error"),
                            tr("You can't define functions recursively!"));
        if (!self)
            return;
        editBox->setFocus();
        return;
    }

    QString name = boxName->text();
    QString f = name + "(x, " + boxParam->text() + ")=" + editBox->toPlainText().remove("\n");

    if (d_user_function_names.contains(name)) {
        int index = d_user_function_names.indexOf(name);
        d_user_functions[index] = f;
        d_user_function_params[index] = boxParam->text();

        if (funcBox->currentItem() && funcBox->currentItem()->text() == name)
            showExpression(index);
    } else {
        d_user_function_names << name;
        d_user_functions << f;
        d_user_function_params << boxParam->text();

        if (categoryBox->currentRow() == 0) {
            funcBox->addItem(name);
            funcBox->setCurrentRow(funcBox->count() - 1);
        }

        if (d_user_function_names.count() > 0 && !boxUseBuiltIn->isEnabled()
            && categoryBox->currentRow() == 0)
            boxUseBuiltIn->setEnabled(true);
    }
    buttonClearUsrList->setEnabled(true);
    emit saveFunctionsList(d_user_functions);
}

void FitDialog::removeUserFunction()
{
    if (!funcBox->currentItem())
        return;
    QString name = funcBox->currentItem()->text();
    if (d_user_function_names.contains(name)) {
        explainBox->setPlainText(QString());

        // C4-#9: remove by position. removeAll() removed by value, so a parameter string
        // shared with another function (the default "a, b") vanished for both and the three
        // parallel lists went out of step.
        const int index = d_user_function_names.indexOf(name);
        if (index >= 0 && index < d_user_function_names.size())
            d_user_function_names.removeAt(index);
        if (index >= 0 && index < d_user_functions.size())
            d_user_functions.removeAt(index);
        if (index >= 0 && index < d_user_function_params.size())
            d_user_function_params.removeAt(index);

        funcBox->clear();
        funcBox->addItems(d_user_function_names);
        funcBox->setCurrentRow(0);

        if (!d_user_function_names.count()) {
            boxUseBuiltIn->setEnabled(false);
            buttonClearUsrList->setEnabled(false);
        }

        emit saveFunctionsList(d_user_functions);
    }
}

void FitDialog::showFitPage()
{
    boxParams->blockSignals(true);
    int param_table_rows = boxParams->rowCount();

    QString par = boxParam->text().simplified();
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList paramList = par.split(QRegExp("[,;]+[\\s]*"), Qt::SkipEmptyParts);
#else
    QStringList paramList = par.split(QRegExp("[,;]+[\\s]*"), QString::SkipEmptyParts);
#endif
    int parameters = paramList.count();
    boxParams->setRowCount(parameters);
    boxParams->showColumn(2);
    boxParams->showColumn(3);
    boxParams->showColumn(4);

    const int minVisRows = qBound(2, parameters, 4);
    const int hdrH = qMax(22, boxParams->horizontalHeader()->height());
    boxParams->setMinimumHeight(qMax(150, 4 + (minVisRows + 1) * hdrH));

    for (int i = param_table_rows; i < paramList.count(); i++) {
        QTableWidgetItem *it = new QTableWidgetItem(paramList[i]);
        it->setFlags(Qt::ItemFlags(Qt::NoItemFlags));
        it->setBackground(QBrush(Qt::lightGray));
        it->setForeground(QBrush(Qt::darkRed));
        QFont font = it->font();
        font.setBold(true);
        it->setFont(font);
        boxParams->setItem(i, 0, it);

        it = new QTableWidgetItem(formatLocaleScalar(1.0, 'f', boxPrecision->value()));
        it->setTextAlignment(Qt::AlignRight);
        boxParams->setItem(i, 1, it);

        QTableWidgetItem *itFix = new QTableWidgetItem();
        itFix->setFlags(Qt::ItemFlags(Qt::NoItemFlags));
        itFix->setBackground(QBrush(Qt::lightGray));
        boxParams->setItem(i, 2, itFix);
        boxParams->setCellWidget(i, 2, new QCheckBox());

        QTableWidgetItem *itLo = new QTableWidgetItem(QString());
        itLo->setTextAlignment(Qt::AlignRight);
        itLo->setToolTip(tr("Optional lower bound (leave blank for -Inf)"));
        boxParams->setItem(i, 3, itLo);

        QTableWidgetItem *itHi = new QTableWidgetItem(QString());
        itHi->setTextAlignment(Qt::AlignRight);
        itHi->setToolTip(tr("Optional upper bound (leave blank for +Inf)"));
        boxParams->setItem(i, 4, itHi);
    }
    for (int i = 0; i < paramList.count(); i++) {
        boxParams->item(i, 0)->setText(paramList[i]);
        if (!boxParams->cellWidget(i, 2)) {
            QTableWidgetItem *itFix = new QTableWidgetItem();
            itFix->setFlags(Qt::ItemFlags(Qt::NoItemFlags));
            itFix->setBackground(QBrush(Qt::lightGray));
            boxParams->setItem(i, 2, itFix);
            boxParams->setCellWidget(i, 2, new QCheckBox());
        }
        if (!boxParams->item(i, 3)) {
            QTableWidgetItem *itLo = new QTableWidgetItem(QString());
            itLo->setTextAlignment(Qt::AlignRight);
            boxParams->setItem(i, 3, itLo);
        }
        if (!boxParams->item(i, 4)) {
            QTableWidgetItem *itHi = new QTableWidgetItem(QString());
            itHi->setTextAlignment(Qt::AlignRight);
            boxParams->setItem(i, 4, itHi);
        }
    }

    boxFunction->setPlainText(editBox->toPlainText().simplified());
    lblFunction->setText(boxName->text() + " (x, " + par + ")");
    boxParams->blockSignals(false);

    autoGuessInitialValues();
    tw->setCurrentWidget(fitPage);
}

void FitDialog::autoGuessInitialValues()
{
    QStringList paramList;
    for (int i = 0; i < boxParams->rowCount(); ++i) {
        if (boxParams->item(i, 0))
            paramList << boxParams->item(i, 0)->text();
    }
    if (paramList.isEmpty())
        return;
    const bool hasCurveInput = (d_graph && boxCurve && !boxCurve->currentText().isEmpty());
    const bool hasTableInput = (!d_graph && d_source_table && inputXColBox && inputYColBox);
    if (!hasCurveInput && !hasTableInput)
        return;

    QPointer<FitDialog> self(this);
    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(this->parent());
    QString fnName = boxName->text().trimmed();
    if ((categoryBox->currentRow() == 1 || categoryBox->currentRow() >= 4) && funcBox->currentItem())
        fnName = funcBox->currentItem()->text().trimmed();

    // Several peaks: the peaks are looked for in the data, like in a fit of its own.
    static const QHash<QString, MultiPeakFit::PeakProfile> kPeakModels = {
        { QStringLiteral("GaussAmp"), MultiPeakFit::GaussAmp },
        { QStringLiteral("Gauss"), MultiPeakFit::Gauss },
        { QStringLiteral("Lorentz"), MultiPeakFit::Lorentz },
        { QStringLiteral("PseudoVoigt"), MultiPeakFit::PseudoVoigt },
        { QStringLiteral("PearsonVII"), MultiPeakFit::PearsonVII }
    };
    const int peakCount = polynomOrderBox->value();
    const bool severalPeaks = peakCount > 1 && kPeakModels.contains(fnName)
            && paramList.size() == 3 * peakCount + 1;
    NonLinearFit builtInFit(app, d_graph);
    MultiPeakFit peakFit(app, d_graph, kPeakModels.value(fnName), peakCount);
    Fit &tmpFit = severalPeaks ? static_cast<Fit &>(peakFit) : builtInFit;
    tmpFit.setSilent(true);
    builtInFit.setParametersList(paramList);
    builtInFit.setFormula(editBox->toPlainText().simplified());
    double xStart = 0.0, xEnd = 0.0;
    const bool rangeOk = resolveEffectiveRange(&xStart, &xEnd) && xStart < xEnd;
    bool guessDataOk = false;
    if (hasCurveInput) {
        guessDataOk = rangeOk ? tmpFit.setDataFromCurve(boxCurve->currentText(), xStart, xEnd)
                              : tmpFit.setDataFromCurve(boxCurve->currentText());
    } else if (hasTableInput) {
        const int r1 = qMax(0, rowFromSpin->value() - 1);
        const int r2 = qMax(r1, rowToSpin->value() - 1);
        const double negInf = -std::numeric_limits<double>::infinity();
        const double posInf = std::numeric_limits<double>::infinity();
        guessDataOk = tmpFit.setDataFromTable(d_source_table, inputXColBox->currentText(),
                                              inputYColBox->currentText(), r1, r2,
                                              rangeOk ? xStart : negInf,
                                              rangeOk ? xEnd : posInf);
    }
    if (!self)
        return;
    if (guessDataOk) {
        if (severalPeaks)
            peakFit.guessInitialValues();
        else
            builtInFit.guessBuiltInParameters(fnName);
        boxParams->blockSignals(true);
        for (int i = 0; i < paramList.count() && i < tmpFit.numParameters(); ++i) {
            QCheckBox *cb = qobject_cast<QCheckBox *>(boxParams->cellWidget(i, 2));
            if (cb && cb->isChecked())
                continue;
            double val = tmpFit.initialGuess(i);
            if (std::isfinite(val) && boxParams->item(i, 1)) {
                boxParams->item(i, 1)->setText(
                        formatLocaleScalar(val, 'g', boxPrecision->value()));
            }
        }
        boxParams->blockSignals(false);
        if (lblFitStatus)
            lblFitStatus->setText(tr("Parameters initialized"));
    }
    updateLivePreview();
}

void FitDialog::showEditPage()
{
    clearPreviewCurve();
    tw->setCurrentWidget(editPage);
}

void FitDialog::showAdvancedPage()
{
    tw->setCurrentWidget(advancedPage);
}

void FitDialog::setFunction(bool ok)
{
    editBox->setEnabled(!ok);
    boxParam->setEnabled(!ok);
    boxName->setEnabled(!ok);
    btnAddFunc->setEnabled(!ok);
    btnAddName->setEnabled(!ok);
    btnAddTxt->setEnabled(!ok);
    buttonClear->setEnabled(!ok);

    // funcBox has no current item while a category list is being rebuilt (the built-in
    // categories check boxUseBuiltIn before selecting a row), so guard the dereference.
    if (ok && funcBox->currentItem()) {
        boxName->setText(funcBox->currentItem()->text());
        editBox->setPlainText(explainBox->toPlainText());

        if (categoryBox->currentRow() == 0 && funcBox->currentRow() >= 0
            && funcBox->currentRow() < d_user_function_params.size())
            boxParam->setText(d_user_function_params[funcBox->currentRow()]);
        else if (categoryBox->currentRow() == 1 || categoryBox->currentRow() >= 4) {
            QString fn = funcBox->currentItem() ? funcBox->currentItem()->text() : QString();
            QStringList lst;
            if ((fn == "Gauss" || fn == "Lorentz" || fn == "PseudoVoigt" || fn == "PearsonVII"
                 || fn == "Voigt" || fn == "DoniachSunjic")
                && !polynomOrderBox->isHidden()) {
                lst = MultiPeakFit::generateParameterList(polynomOrderBox->value());
            } else if (fn == "GaussAmp" && !polynomOrderBox->isHidden()
                       && polynomOrderBox->value() > 1) {
                lst = MultiPeakFit::generateParameterList(polynomOrderBox->value());
            } else if (fn == "Polynomial") {
                lst = PolynomialFit::generateParameterList(polynomOrderBox->value());
            } else {
                lst = NonLinearFit::builtInModelParameters(fn);
                if (lst.isEmpty())
                    lst << "A" << "xc" << "w" << "y0";
            }
            boxParam->setText(lst.join(", "));
        } else if (categoryBox->currentRow() == 3 && d_plugin_params.size() > 0
                   && funcBox->currentRow() >= 0
                   && funcBox->currentRow() < d_plugin_params.size())
            boxParam->setText(d_plugin_params[funcBox->currentRow()]);
    }
    updateCustomEditPaneVisibility();
}

void FitDialog::updateCustomEditPaneVisibility()
{
    if (!customEditPane)
        return;
    const int cat = categoryBox ? categoryBox->currentRow() : 0;
    const bool showEditor =
            (cat == 0) || (cat == 2) || (boxUseBuiltIn && !boxUseBuiltIn->isChecked());
    customEditPane->setVisible(showEditor);
}

void FitDialog::clearUserFunctions()
{
    d_user_functions.clear();
    d_user_function_names.clear();
    d_user_function_params.clear();
    if (categoryBox->currentRow() == 0) {
        funcBox->clear();
        explainBox->clear();
        boxUseBuiltIn->setEnabled(false);
        buttonClearUsrList->setEnabled(false);
    }
    emit clearFunctionsList();
}

void FitDialog::insertFunctionsList(const QStringList &list)
{
    addUserFunctions(list);
}

void FitDialog::addUserFunctions(const QStringList &list)
{
    if (!list.count()) {
        boxUseBuiltIn->setEnabled(false);
        return;
    }

    for (int i = 0; i < list.count(); i++) {
        QString s = list.at(i).simplified();
        if (!s.isEmpty()) {
            // "name(x, a, b)=formula"; the name may contain parentheses as well: "Voce (mod)"
            static const QRegularExpression argsRe(QStringLiteral("\\(\\s*x\\s*,[^()]*\\)\\s*="));
            const int argsPos = s.indexOf(argsRe);
            int pos1 = (argsPos >= 0) ? argsPos : s.indexOf('(', 0);
            int pos2 = (pos1 >= 0) ? s.indexOf(')', pos1) : -1;
            if (pos1 < 0 || pos2 <= pos1)
                continue;
            const QString args = s.mid(pos1 + 1, pos2 - pos1 - 1);
            const int commaPos = args.indexOf(',');
            if (commaPos < 0)
                continue;
            const QString params = args.mid(commaPos + 1).trimmed();
            if (params.isEmpty())
                continue;
            d_user_functions << s;
            d_user_function_names << s.left(pos1).trimmed();
            d_user_function_params << params;
        }
    }
}

void FitDialog::showFunctionsList(int category)
{
    boxUseBuiltIn->setChecked(false);
    boxUseBuiltIn->setEnabled(false);
    boxUseBuiltIn->hide();
    buttonPlugins->hide();
    buttonClearUsrList->hide();
    buttonClearUsrList->setEnabled(false);
    btnDelFunc->setEnabled(false);
    funcBox->blockSignals(true);
    funcBox->clear();
    explainBox->clear();
    polynomOrderLabel->hide();
    polynomOrderBox->hide();

    switch (category) {
    case 0:
        if (d_user_function_names.count() > 0) {
            showUserFunctions();
            buttonClearUsrList->show();
            boxUseBuiltIn->setEnabled(true);
            buttonClearUsrList->setEnabled(true);
        }

        boxUseBuiltIn->setText(tr("Fit with selected &user function"));
        boxUseBuiltIn->show();
        buttonClearUsrList->show();
        btnDelFunc->setEnabled(true);
        break;

    case 1:
        // C4-4: selecting a model applies it right away (as in the model categories);
        // unticking the box is still possible to edit the expression by hand.
        boxUseBuiltIn->setText(tr("Fit using &built-in function"));
        boxUseBuiltIn->show();
        boxUseBuiltIn->setEnabled(true);
        for (const QString &fn : d_built_in_function_names) {
            if (!isRedundantBuiltInModel(fn))
                funcBox->addItem(fn);
        }
        boxUseBuiltIn->setChecked(true);
        break;

    case 2:
        showParseFunctions();
        break;

    case 3:
        buttonPlugins->show();
        boxUseBuiltIn->setText(tr("Fit using &plugin function"));
        boxUseBuiltIn->show();
        if (d_plugin_function_names.size() > 0) {
            funcBox->addItems(d_plugin_function_names);
            boxUseBuiltIn->setEnabled(true);
        }
        break;

    default: {
        static const char *const kCats[] = {
            "Peak Functions",
            "Exponential",
            "Sigmoidal / Growth",
            "Materials / Metallurgy / Physics",
            "Waveform / Periodic",
            "Power / Logarithmic / Rational / Polynomial"
        };
        int catIdx = category - 4;
        if (catIdx >= 0 && catIdx < 6) {
            QString targetCat = QString::fromLatin1(kCats[catIdx]);
            for (const QString &mName : NonLinearFit::builtInModelNames()) {
                if (isRedundantBuiltInModel(mName))
                    continue;
                if (NonLinearFit::builtInModelCategory(mName) == targetCat)
                    funcBox->addItem(mName);
            }
            boxUseBuiltIn->setText(tr("Fit using &built-in function"));
            boxUseBuiltIn->show();
            boxUseBuiltIn->setEnabled(true);
            boxUseBuiltIn->setChecked(true);
        }
        break;
    }
    }
    funcBox->blockSignals(false);
    funcBox->setCurrentRow(0);
    updateCustomEditPaneVisibility();
}

bool FitDialog::jumpToModel(const QString &entry)
{
    QString name = entry.section(QStringLiteral(" \u2014 "), 0, 0).trimmed();
    name = name.section(QStringLiteral(" ["), 0, 0).trimmed();
    if (name.isEmpty())
        return false;
    // Case-insensitive match against the built-in Origin model names
    QString canonical;
    for (const QString &mName : NonLinearFit::builtInModelNames()) {
        if (mName.compare(name, Qt::CaseInsensitive) == 0) {
            canonical = mName;
            break;
        }
    }
    if (canonical.isEmpty())
        return false;
    canonical = canonicalDialogModelName(canonical);

    static const char *const kCats[] = { "Peak Functions",
                                         "Exponential",
                                         "Sigmoidal / Growth",
                                         "Materials / Metallurgy / Physics",
                                         "Waveform / Periodic",
                                         "Power / Logarithmic / Rational / Polynomial" };
    const QString cat = NonLinearFit::builtInModelCategory(canonical);
    int row = -1;
    for (int k = 0; k < 6; ++k) {
        if (cat == QString::fromLatin1(kCats[k])) {
            row = 4 + k;
            break;
        }
    }
    if (row < 0)
        return false;
    if (categoryBox->currentRow() != row)
        categoryBox->setCurrentRow(row);
    const QList<QListWidgetItem *> hits = funcBox->findItems(canonical, Qt::MatchExactly);
    if (hits.isEmpty())
        return false;
    funcBox->setCurrentItem(hits.first());
    if (modelSearchBox) {
        modelSearchBox->blockSignals(true);
        modelSearchBox->clear();
        modelSearchBox->blockSignals(false);
    }
    funcBox->setFocus();
    return true;
}

QStringList FitDialog::recentModels()
{
    QStringList list = ApplicationWindow::getSettings()
                               .value(QStringLiteral("/Fit/RecentModels"))
                               .toStringList();
    list.removeAll(QString());
    while (list.size() > kMaxRecentModels)
        list.removeLast();
    return list;
}

void FitDialog::recordRecentModel(const QString &modelName)
{
    const QString name = modelName.trimmed();
    if (name.isEmpty())
        return;
    QStringList list = recentModels();
    list.removeAll(name);
    list.prepend(name);
    while (list.size() > kMaxRecentModels)
        list.removeLast();
    ApplicationWindow::getSettings().setValue(QStringLiteral("/Fit/RecentModels"), list);
}

void FitDialog::clearRecentModels()
{
    ApplicationWindow::getSettings().remove(QStringLiteral("/Fit/RecentModels"));
}

void FitDialog::refreshRecentModelsBox()
{
    if (!recentModelBox)
        return;
    registerFitDialogJapaneseStrings();
    const QStringList list = recentModels();
    QSignalBlocker blocker(recentModelBox);
    recentModelBox->clear();
    if (list.isEmpty()) {
        recentModelBox->addItem(tr("(none yet)"));
        recentModelBox->setEnabled(false);
        return;
    }
    recentModelBox->addItem(tr("Choose a recent model"));
    for (const QString &name : list)
        recentModelBox->addItem(name, name);
    recentModelBox->setCurrentIndex(0);
    recentModelBox->setEnabled(true);
}

bool FitDialog::selectRecentModel(const QString &modelName)
{
    const QString name = modelName.trimmed();
    if (name.isEmpty())
        return false;
    if (jumpToModel(name))
        return true;
    // legacy built-in functions (Boltzmann, ExpDecay1, ...) live in the "Built-in" category
    if (!d_built_in_function_names.contains(name))
        return false;
    if (categoryBox->currentRow() != 1)
        categoryBox->setCurrentRow(1);
    const QList<QListWidgetItem *> hits = funcBox->findItems(name, Qt::MatchExactly);
    if (hits.isEmpty())
        return false;
    funcBox->setCurrentItem(hits.first());
    boxUseBuiltIn->setChecked(true);
    funcBox->setFocus();
    return true;
}

void FitDialog::choosePluginsFolder()
{
    QPointer<FitDialog> self(this);
    QPointer<ApplicationWindow> app(qobject_cast<ApplicationWindow *>(this->parent()));
    if (!app)
        return;
    QPointer<QWidget> dlgParent(parentWidget());
    SafeWidgetGuard<QFileDialog> fileGuard{ QPointer<QFileDialog>(
            new QFileDialog(dlgParent.data(), tr("Choose the plugins folder"),
                            QDir::currentPath())) };
    if (!fileGuard.ptr)
        return;
    fileGuard.ptr->setFileMode(QFileDialog::Directory);
    fileGuard.ptr->setOption(QFileDialog::ShowDirsOnly, true);
    const int res = fileGuard.ptr->exec();
    if (!self || !app || !fileGuard.ptr || res != QDialog::Accepted)
        return;
    const QStringList selected = fileGuard.ptr->selectedFiles();
    const QString dir = selected.isEmpty() ? QString() : selected.first();
    if (dir.isEmpty())
        return;
    {
        d_plugin_files_list.clear();
        d_plugin_function_names.clear();
        d_plugin_functions.clear();
        d_plugin_params.clear();
        funcBox->clear();
        explainBox->clear();

        app->fitPluginsPath = dir;
        loadPlugins();
        if (d_plugin_function_names.size() > 0) {
            funcBox->addItems(d_plugin_function_names);
            if (!boxUseBuiltIn->isEnabled())
                boxUseBuiltIn->setEnabled(true);

            funcBox->setCurrentRow(0);
        } else
            boxUseBuiltIn->setEnabled(false);
    }
}

QString FitDialog::pluginFolder(const QString &chosen, const QString &appDir)
{
    const QString own = appDir + QStringLiteral("/fitPlugins");
    if (!QFileInfo(own).isDir())
        return chosen;
#ifdef PLUGIN_PATH
    // The folder of the machine that built the program, written to the settings as the default.
    if (chosen == QLatin1String(PLUGIN_PATH))
        return own;
#endif
    return !chosen.isEmpty() && QFileInfo(chosen).isDir() ? chosen : own;
}

void FitDialog::loadPlugins()
{
    typedef char *(*fitFunc)();

    ApplicationWindow *app = (ApplicationWindow *)this->parent();
    QString path = pluginFolder(app->fitPluginsPath, qApp->applicationDirPath()) + "/";
    QDir dir(path);
    QStringList lst = dir.entryList(QDir::Files | QDir::NoSymLinks);

    for (int i = 0; i < lst.count(); i++) {
        QLibrary lib(path + lst[i]);

        fitFunc name = (fitFunc)lib.resolve("name");
        fitFunc function = (fitFunc)lib.resolve("function");
        fitFunc params = (fitFunc)lib.resolve("parameters");

        if (name && function && params) {
            d_plugin_function_names << QString(name());
            d_plugin_functions << QString(function());
            d_plugin_params << QString(params());
            d_plugin_files_list << lib.fileName();
        }
    }
}

void FitDialog::showUserFunctions()
{
    funcBox->addItems(d_user_function_names);
}

void FitDialog::setBuiltInFunctionNames()
{
    d_built_in_function_names << "Boltzmann"
                              << "ExpGrowth"
                              << "ExpDecay1"
                              << "ExpDecay2"
                              << "ExpDecay3"
                              << "GaussAmp"
                              << "Gauss"
                              << "Lorentz"
                              << "Polynomial"
                              << "PseudoVoigt"
                              << "PearsonVII"
                              << "VoigtApprox"
                              << "LogNormal";
    for (const QString &mName : NonLinearFit::builtInModelNames()) {
        if (!d_built_in_function_names.contains(mName))
            d_built_in_function_names << mName;
    }
}

void FitDialog::setBuiltInFunctions()
{
    d_built_in_functions.clear();
    for (const QString &fn : d_built_in_function_names) {
        if (fn == "Polynomial")
            d_built_in_functions << "a0+a1*x+a2*x^2";
        else if (fn == "PseudoVoigt")
            d_built_in_functions << "y0+A*(0.5*2/PI*w/(4*(x-xc)^2+w^2)+0.5*sqrt(4*ln(2)/PI)/w*exp(-4*ln(2)*((x-xc)/w)^2))";
        else if (fn == "PearsonVII")
            d_built_in_functions << "y0+A*(1+(sqrt(2)-1)*(2*(x-xc)/w)^2)^(-2)";
        else
            d_built_in_functions << NonLinearFit::builtInModelFormula(fn);
    }
}

void FitDialog::showParseFunctions()
{
    funcBox->addItems(MyParser::functionsList());
}

void FitDialog::showExpression(int function)
{
    if (function < 0)
        return;

    if (categoryBox->currentRow() == 2) {
        explainBox->setPlainText(MyParser::explainFunction(function));
    } else if (categoryBox->currentRow() == 1 || categoryBox->currentRow() >= 4) {
        QString fn = funcBox->currentItem() ? funcBox->currentItem()->text() : QString();
        polynomOrderLabel->hide();
        polynomOrderBox->hide();

        if (fn == "GaussAmp") {
            polynomOrderLabel->setText(tr("Peaks"));
            polynomOrderLabel->show();
            polynomOrderBox->show();
            if (polynomOrderBox->value() > 1)
                explainBox->setPlainText(MultiPeakFit::generateFormula(polynomOrderBox->value(),
                                                                       MultiPeakFit::GaussAmp));
            else
                explainBox->setPlainText(NonLinearFit::builtInModelFormula("GaussAmp"));
        } else if (fn == "Gauss") {
            polynomOrderLabel->setText(tr("Peaks"));
            polynomOrderLabel->show();
            polynomOrderBox->show();
            explainBox->setPlainText(
                    MultiPeakFit::generateFormula(polynomOrderBox->value(), MultiPeakFit::Gauss));
        } else if (fn == "Lorentz") {
            polynomOrderLabel->setText(tr("Peaks"));
            polynomOrderLabel->show();
            polynomOrderBox->show();
            explainBox->setPlainText(
                    MultiPeakFit::generateFormula(polynomOrderBox->value(), MultiPeakFit::Lorentz));
        } else if (fn == "Polynomial") {
            polynomOrderLabel->setText(tr("Polynomial Order"));
            polynomOrderLabel->show();
            polynomOrderBox->show();
            explainBox->setPlainText(PolynomialFit::generateFormula(polynomOrderBox->value()));
        } else if (fn == "PseudoVoigt") {
            polynomOrderLabel->setText(tr("Peaks"));
            polynomOrderLabel->show();
            polynomOrderBox->show();
            explainBox->setPlainText(MultiPeakFit::generateFormula(polynomOrderBox->value(),
                                                                   MultiPeakFit::PseudoVoigt));
        } else if (fn == "PearsonVII" && categoryBox->currentRow() == 1) {
            polynomOrderLabel->setText(tr("Peaks"));
            polynomOrderLabel->show();
            polynomOrderBox->show();
            explainBox->setPlainText(MultiPeakFit::generateFormula(polynomOrderBox->value(),
                                                                   MultiPeakFit::PearsonVII));
        } else {
            polynomOrderBox->setValue(1);
            QString expr = NonLinearFit::builtInModelFormula(fn);
            const int fnIdx = d_built_in_function_names.indexOf(fn);
            if (expr.isEmpty() && fnIdx >= 0 && fnIdx < d_built_in_functions.size())
                expr = d_built_in_functions[fnIdx];
            explainBox->setPlainText(expr);
            QString desc = NonLinearFit::builtInModelDescription(fn);
            if (!desc.isEmpty())
                explainBox->setToolTip(desc);
        }
        setFunction(boxUseBuiltIn->isChecked());
    } else if (categoryBox->currentRow() == 0) {
        if (d_user_functions.size() > function) {
            const int eqPos = definitionEqualSign(d_user_functions[function],
                                                  d_user_function_names.value(function));
            explainBox->setPlainText(eqPos >= 0 ? d_user_functions[function].mid(eqPos + 1)
                                                : d_user_functions[function]);
        } else
            explainBox->clear();
        setFunction(boxUseBuiltIn->isChecked());
    } else if (categoryBox->currentRow() == 3) {
        if (d_plugin_functions.size() > 0) {
            explainBox->setPlainText(d_plugin_functions[function]);
            setFunction(boxUseBuiltIn->isChecked());
        } else
            explainBox->clear();
    }
}

void FitDialog::pasteExpression()
{
    QString f = explainBox->toPlainText();
    if (categoryBox->currentRow() == 2) { // basic parser function
        f = f.left(f.indexOf("(", 0) + 1);
        if (editBox->textCursor().hasSelection()) {
            QString markedText = editBox->textCursor().selectedText();
            editBox->insertPlainText(f + markedText + ")");
        } else
            editBox->insertPlainText(f + ")");
    } else
        editBox->insertPlainText(f);

    editBox->setFocus();
}

void FitDialog::pasteFunctionName()
{
    if (!funcBox->currentItem())
        return;
    editBox->insertPlainText(funcBox->currentItem()->text());
    editBox->setFocus();
}

void FitDialog::accept()
{
    performFit(-1);
}

void FitDialog::fitOneIteration()
{
    performFit(1);
}

bool FitDialog::performFit(int maxIterationsOverride)
{
    const bool hasTableInput = (!d_graph && d_source_table && inputXColBox && inputYColBox);
    if ((!d_graph && !hasTableInput) || d_accept_depth > 0)
        return false;
    QPointer<FitDialog> self(this);
    struct AcceptDepthGuard {
        QPointer<FitDialog> dlg;
        QPointer<Fit> *fitterSlot = nullptr;
        explicit AcceptDepthGuard(FitDialog *d, QPointer<Fit> *slot) : dlg(d), fitterSlot(slot)
        {
            if (dlg) {
                if (dlg->d_accept_depth == 0 && fitterSlot)
                    *fitterSlot = dlg->d_fitter;
                ++dlg->d_accept_depth;
            }
        }
        ~AcceptDepthGuard()
        {
            if (dlg) {
                --dlg->d_accept_depth;
            } else if (fitterSlot && *fitterSlot) {
                delete fitterSlot->data();
                *fitterSlot = nullptr;
            }
        }
    };
    QPointer<Fit> activeFitter;
    AcceptDepthGuard acceptGuard(this, &activeFitter);
    QPointer<QWidget> msgParent(parentWidget());
    auto *undoApp = qobject_cast<ApplicationWindow *>(parent());
    // The step of the graph comes after (is undone before) the one of the result sheet.
    const ScopedMultiLayerUndoStep graphStep(d_graph ? d_graph->multiLayerParent() : nullptr,
                                             tr("Fit Curve"));
    const ScopedProjectUndoStep oneStep(undoApp ? undoApp->project() : nullptr);

    QString curve;
    bool isAutoFullRange = false;
    if (d_graph) {
        curve = boxCurve->currentText();
        QStringList curvesList = d_graph->analysableCurvesList();
        if (curve.isEmpty() || (!curvesList.contains(curve) && !d_graph->curvesList().contains(curve))) {
            SafeModal::critical(
                    msgParent.data(), tr("Warning"),
                    tr("The curve <b> %1 </b> doesn't exist anymore! Operation aborted!").arg(curve));
            if (!self)
                return false;
            boxCurve->clear();
            boxCurve->addItems(curvesList);
            return false;
        }
        if (d_graph->curveIndex(curve) >= 0) {
            double cMin = 0.0, cMax = 0.0;
            d_graph->range(d_graph->curveIndex(curve), cMin, cMax);
            if (cMin > cMax)
                std::swap(cMin, cMax);
            const QString fromTxt = boxFrom ? boxFrom->text().trimmed() : QString();
            const QString toTxt = boxTo ? boxTo->text().trimmed() : QString();
            isAutoFullRange =
                    (!d_default_from_text.isEmpty() && fromTxt == d_default_from_text
                     && !d_default_to_text.isEmpty() && toTxt == d_default_to_text
                     && d_exact_from == cMin && d_exact_to == cMax);
        }
    } else if (!d_source_table || inputXColBox->count() == 0 || inputYColBox->count() == 0) {
        SafeModal::warning(msgParent.data(), tr("Warning"),
                           tr("Please select a valid table and X/Y columns."));
        return false;
    }

    if (!validInitialValues() || !self || (!d_graph && !d_source_table))
        return false;

    double start = 0.0, end = 0.0, eps = 0.0;
    QString errMsg;
    if (!resolveEffectiveRange(&start, &end, &errMsg)) {
        SafeModal::critical(msgParent.data(), tr("Range limit error"), errMsg);
        if (!self)
            return false;
        boxFrom->setFocus();
        return false;
    }

    if (start >= end) {
        SafeModal::critical(msgParent.data(), tr("Input error"),
                            tr("Please enter x limits that satisfy: from < end!"));
        if (!self)
            return false;
        boxTo->setFocus();
        return false;
    }

    if (!evalScalarExpr(boxTolerance->text().toLower(), &eps, &errMsg)) {
        SafeModal::critical(msgParent.data(), tr("Tolerance input error"), errMsg);
        if (!self)
            return false;
        boxTolerance->setFocus();
        return false;
    }

    if (eps <= 0.0 || eps >= 1.0) {
        SafeModal::critical(msgParent.data(), tr("Tolerance input error"),
                            tr("The tolerance value must be positive and less than 1!"));
        if (!self)
            return false;
        boxTolerance->setFocus();
        return false;
    }

    const int rows = boxParams->rowCount();
    if (rows <= 0)
        return false;

    QStringList parameters;
    std::vector<double> paramsInit(static_cast<size_t>(rows), 0.0);
    std::vector<double> loBounds(static_cast<size_t>(rows), -std::numeric_limits<double>::infinity());
    std::vector<double> hiBounds(static_cast<size_t>(rows), std::numeric_limits<double>::infinity());
    std::vector<bool> hasBounds(static_cast<size_t>(rows), false);

    // A parameter wins over a saved or built-in function of the same name.
    for (int i = 0; i < rows; i++) {
        if (boxParams->item(i, 0))
            parameters << boxParams->item(i, 0)->text();
    }
    QString formula = expandUserFunctions(boxFunction->toPlainText(), d_user_function_names,
                                          d_user_functions, parameters);

    // define variables for builtin functions used in formula
    for (int i = 0; i < d_built_in_function_names.count() && i < d_built_in_functions.count(); i++) {
        const QString &biName = d_built_in_function_names[i];
        if (biName.isEmpty() || parameters.contains(biName))
            continue;
        QRegularExpression re(QStringLiteral("\\b") + QRegularExpression::escape(biName)
                              + QStringLiteral("\\b"));
        if (re.match(formula).hasMatch())
            formula.prepend(QString("%1=%2\n").arg(biName, d_built_in_functions[i]));
    }

    for (int i = 0; i < rows; i++) {
        QTableWidgetItem *nameItem = boxParams->item(i, 0);
        QTableWidgetItem *valItem = boxParams->item(i, 1);
        if (!nameItem || !valItem)
            return false;

        double v = 0.0;
        if (!evalScalarExpr(valItem->text(), &v, &errMsg)) {
            SafeModal::critical(msgParent.data(), tr("Initial guess error"), errMsg);
            if (!self)
                return false;
            boxParams->setCurrentCell(i, 1);
            return false;
        }
        paramsInit[static_cast<size_t>(i)] = v;

        const QString loTxt = boxParams->item(i, 3) ? boxParams->item(i, 3)->text().trimmed() : QString();
        const QString hiTxt = boxParams->item(i, 4) ? boxParams->item(i, 4)->text().trimmed() : QString();
        if (!loTxt.isEmpty() || !hiTxt.isEmpty()) {
            double loVal = -std::numeric_limits<double>::infinity();
            double hiVal = std::numeric_limits<double>::infinity();
            if (!loTxt.isEmpty() && !evalScalarExpr(loTxt, &loVal, &errMsg)) {
                SafeModal::critical(
                        msgParent.data(), tr("Bound input error"),
                        tr("Invalid lower bound for parameter '%1': %2").arg(nameItem->text(), errMsg));
                if (!self)
                    return false;
                boxParams->setCurrentCell(i, 3);
                return false;
            }
            if (!hiTxt.isEmpty() && !evalScalarExpr(hiTxt, &hiVal, &errMsg)) {
                SafeModal::critical(
                        msgParent.data(), tr("Bound input error"),
                        tr("Invalid upper bound for parameter '%1': %2").arg(nameItem->text(), errMsg));
                if (!self)
                    return false;
                boxParams->setCurrentCell(i, 4);
                return false;
            }
            if (loVal > hiVal) {
                SafeModal::critical(
                        msgParent.data(), tr("Bound input error"),
                        tr("Lower bound must be <= upper bound for parameter '%1'.")
                                .arg(nameItem->text()));
                if (!self)
                    return false;
                boxParams->setCurrentCell(i, 3);
                return false;
            }
            loBounds[static_cast<size_t>(i)] = loVal;
            hiBounds[static_cast<size_t>(i)] = hiVal;
            hasBounds[static_cast<size_t>(i)] = true;
        }
    }

    const int catRow = categoryBox ? categoryBox->currentRow() : -1;
    const bool useBuiltInCat = boxUseBuiltIn->isChecked() && (catRow == 1 || catRow >= 4);
    const bool usePluginCat = boxUseBuiltIn->isChecked() && catRow == 3;
    QString builtInFuncName;
    if (useBuiltInCat) {
        if (!funcBox->currentItem()) {
            SafeModal::warning(msgParent.data(), tr("Input error"),
                               tr("Please select a fit function."));
            return false;
        }
        builtInFuncName = funcBox->currentItem()->text();
        auto checkTauNonZero = [&](int idx) -> bool {
            if (idx < rows && std::abs(paramsInit[static_cast<size_t>(idx)]) < 1e-300) {
                SafeModal::critical(
                        msgParent.data(), tr("Initial guess error"),
                        tr("Initial time constant '%1' cannot be zero.")
                                .arg(parameters.value(idx)));
                if (self)
                    boxParams->setCurrentCell(idx, 1);
                return false;
            }
            return true;
        };
        if ((builtInFuncName == "ExpDecay1" || builtInFuncName == "ExpGrowth")
            && !checkTauNonZero(1))
            return false;
        if (builtInFuncName == "ExpDecay2" && (!checkTauNonZero(1) || !checkTauNonZero(3)))
            return false;
        if (builtInFuncName == "ExpDecay3"
            && (!checkTauNonZero(1) || !checkTauNonZero(3) || !checkTauNonZero(5)))
            return false;
    } else if (usePluginCat) {
        const int pluginRow = funcBox ? funcBox->currentRow() : -1;
        if (pluginRow < 0 || pluginRow >= d_plugin_files_list.size()) {
            SafeModal::warning(msgParent.data(), tr("Input error"),
                               tr("Please select a plugin fit function."));
            return false;
        }
    }

    if (!self || (!d_graph && !d_source_table))
        return false;

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(this->parent());

    QPointer<MultiLayer> createdPlotMl;
    const bool tableModeBefore = (d_graph == nullptr);
    QString tableXShort;
    QString tableYShort;
    int tableRowStart = 0;
    int tableRowEnd = -1;
    if (tableModeBefore && d_source_table) {
        tableXShort = inputXColBox ? inputXColBox->currentText() : QString();
        tableYShort = inputYColBox ? inputYColBox->currentText() : QString();
        tableRowStart = rowFromSpin ? qMax(0, rowFromSpin->value() - 1) : 0;
        tableRowEnd = rowToSpin ? qMax(tableRowStart, rowToSpin->value() - 1) : -1;
    }

    if (!d_graph && maxIterationsOverride <= 0 && chkPlotFitCurve && chkPlotFitCurve->isChecked()
        && app && d_source_table && inputYColBox) {
        const QString xFull =
                tableXShort.isEmpty() ? QString() : (d_source_table->name() + "_" + tableXShort);
        const QString yFull = d_source_table->name() + "_" + tableYShort;
        if (MultiLayer *ml = app->multilayerPlot(d_source_table, QStringList() << yFull,
                                                 Graph::Scatter, tableRowStart, tableRowEnd,
                                                 xFull)) {
            Graph *newG = ml->activeGraph();
            const QStringList curves = newG ? newG->analysableCurvesList() : QStringList();
            if (newG && !curves.isEmpty()) {
                createdPlotMl = ml;
                d_graph = newG;
                d_result_box = nullptr;
                d_result_box_graph = nullptr;
                d_result_box_key = -1;
                updateTableModeUi();
                curve = curves.first();
                if (boxCurve) {
                    boxCurve->clear();
                    boxCurve->addItems(curves);
                    const int cIdx = boxCurve->findText(curve);
                    if (cIdx >= 0)
                        boxCurve->setCurrentIndex(cIdx);
                }
                connect(d_graph, SIGNAL(closedGraph()), this, SLOT(close()));
                connect(d_graph, &QObject::destroyed, this, [this]() {
                    d_graph = nullptr;
                    close();
                });
                connect(d_graph, SIGNAL(dataRangeChanged()), this, SLOT(changeDataRange()));
                isAutoFullRange = true;
            } else {
                ml->askOnCloseEvent(false);
                ml->close();
            }
        }
    }

    auto rollbackCreatedPlot = [&]() {
        if (!createdPlotMl)
            return;
        if (d_graph) {
            disconnect(d_graph, nullptr, this, nullptr);
            d_graph = nullptr;
        }
        curve.clear();
        isAutoFullRange = false;
        updateTableModeUi();
        createdPlotMl->askOnCloseEvent(false);
        createdPlotMl->close();
        createdPlotMl = nullptr;
    };

    if (d_fitter) {
        delete d_fitter;
        d_fitter = 0;
        activeFitter = nullptr;
    }

    if (useBuiltInCat) {
        const size_t minBuiltInSize =
                std::max<size_t>({ paramsInit.size(), 8,
                                   size_t(3 * std::max(1, polynomOrderBox->value()) + 1) });
        if (paramsInit.size() < minBuiltInSize)
            paramsInit.resize(minBuiltInSize, 1.0);
        fitBuiltInFunction(builtInFuncName, paramsInit.data());
        activeFitter = d_fitter;
    } else if (usePluginCat) {
        d_fitter = new PluginFit(app, d_graph);
        activeFitter = d_fitter;
        const bool pluginLoaded =
                ((PluginFit *)d_fitter)->load(d_plugin_files_list[funcBox->currentRow()]);
        if (!self)
            return false;
        if (!pluginLoaded) {
            delete d_fitter;
            d_fitter = 0;
            activeFitter = nullptr;
            rollbackCreatedPlot();
            return false;
        }
        const int needP = d_fitter->numParameters();
        if (needP > 0) {
            if (int(paramsInit.size()) < needP)
                paramsInit.resize(static_cast<size_t>(needP), 1.0);
            d_fitter->setInitialGuesses(paramsInit.data());
        }
    } else {
        d_fitter = new NonLinearFit(app, d_graph);
        activeFitter = d_fitter;
        ((NonLinearFit *)d_fitter)->setParametersList(parameters);
        ((NonLinearFit *)d_fitter)->setFormula(formula);
        const int needP = d_fitter->numParameters();
        if (needP > 0) {
            if (int(paramsInit.size()) < needP)
                paramsInit.resize(static_cast<size_t>(needP), 1.0);
            d_fitter->setInitialGuesses(paramsInit.data());
        }
    }

    if (d_fitter) {
        const bool isPolyOrLinear = (dynamic_cast<PolynomialFit *>(d_fitter) != nullptr);
        for (int i = 0; i < rows && i < d_fitter->numParameters(); ++i) {
            if (isPolyOrLinear)
                d_fitter->setInitialGuess(i, paramsInit[static_cast<size_t>(i)]);
            QCheckBox *cb = qobject_cast<QCheckBox *>(boxParams->cellWidget(i, 2));
            if (cb && cb->isChecked())
                d_fitter->setParameterFixed(i, true);
            if (hasBounds[static_cast<size_t>(i)])
                d_fitter->setParameterBounds(i, loBounds[static_cast<size_t>(i)],
                                             hiBounds[static_cast<size_t>(i)]);
        }
    }

    bool dataOk = false;
    if (d_fitter) {
        if (d_graph) {
            dataOk = d_fitter->setDataFromCurve(curve, start, end);
        } else if (d_source_table) {
            const int r1 = qMax(0, rowFromSpin->value() - 1);
            const int r2 = qMax(r1, rowToSpin->value() - 1);
            dataOk = d_fitter->setDataFromTable(d_source_table, inputXColBox->currentText(),
                                                inputYColBox->currentText(), r1, r2, start, end);
        }
    }
    if (!self)
        return false;
    if (!dataOk) {
        delete d_fitter;
        d_fitter = 0;
        activeFitter = nullptr;
        rollbackCreatedPlot();
        return false;
    }

    const int weightIdx = boxYErrorSource->currentIndex();
    const QString colFullName = tableNamesBox->currentText() + "_" + colNamesBox->currentText();
    bool weightOk = false;
    if (weightIdx >= 0 && weightIdx <= 3) {
        weightOk = d_fitter->setYErrorSource((Fit::ErrorSource)weightIdx, colFullName);
    } else if (weightIdx == 4) {
        weightOk = d_fitter->setWeightingMethod(Fit::WeightDirect, colFullName);
    } else if (weightIdx == 5) {
        weightOk = d_fitter->setWeightingMethod(Fit::WeightProportional);
    } else if (weightIdx == 6) {
        weightOk = d_fitter->setWeightingMethod(Fit::WeightVariance, colFullName);
    }
    if (!self)
        return false;
    if (!weightOk) {
        if (weightIdx == 4 || weightIdx == 6) {
            SafeModal::critical(msgParent.data(), tr("Weighting Error"),
                                tr("Could not read valid weight/variance values from column %1.")
                                        .arg(colFullName));
        }
        if (!self)
            return false;
        delete d_fitter;
        d_fitter = 0;
        activeFitter = nullptr;
        rollbackCreatedPlot();
        return false;
    }

    if (boxLinearConstraints && !boxLinearConstraints->text().trimmed().isEmpty()) {
        if (!d_fitter->setLinearConstraintExpr(boxLinearConstraints->text().trimmed())) {
            SafeModal::critical(
                    msgParent.data(), tr("Linear Constraint Error"),
                    tr("Invalid or inconsistent linear parameter constraint expression:\n%1")
                            .arg(boxLinearConstraints->text().trimmed()));
            if (!self)
                return false;
            delete d_fitter;
            d_fitter = 0;
            activeFitter = nullptr;
            rollbackCreatedPlot();
            return false;
        }
    }

    if (chkLivePreview && chkLivePreview->isChecked()) {
        chkLivePreview->blockSignals(true);
        chkLivePreview->setChecked(false);
        chkLivePreview->blockSignals(false);
    }
    clearPreviewCurve();

    if (!self)
        return false;
    if (!d_graph && !d_source_table) {
        delete d_fitter;
        d_fitter = 0;
        activeFitter = nullptr;
        return false;
    }

    const bool isStepIter = (maxIterationsOverride > 0);
    const int effMaxIter = isStepIter ? maxIterationsOverride : boxPoints->value();
    const bool plotResult = d_graph != nullptr && (!chkPlotFitCurve || chkPlotFitCurve->isChecked());
    d_fitter->suppressCurveOutput(!plotResult || isStepIter);
    d_fitter->setTolerance(eps);
    d_fitter->setAlgorithm((Fit::Algorithm)boxAlgorithm->currentIndex());
    d_fitter->setColor(btnColor->color());
    d_fitter->generateFunction(generatePointsBtn->isChecked(), generatePointsBox->value());
    d_fitter->setMaximumIterations(effMaxIter);
    d_fitter->scaleErrors(scaleErrorsBox->isChecked());
    d_fitter->enableConfidenceBand(!isStepIter && confBandBox && confBandBox->isChecked(), 0.95);
    d_fitter->enablePredictionBand(!isStepIter && predBandBox && predBandBox->isChecked(), 0.95);

    if (auto *mpf = dynamic_cast<MultiPeakFit *>(d_fitter)) {
        if (mpf->peaks() > 1) {
            mpf->enablePeakCurves(app ? app->generatePeakCurves : false);
            if (app)
                mpf->setPeakCurvesColor(app->peakCurvesColor);
        }
    }

    // FitDialog manages its own single summary box via summaryOnGraphBox below, so
    // suppress PolynomialFit's automatic showLegend() duplicate.
    d_fitter->setProperty("_tg_skip_poly_legend", true);
    if (isStepIter)
        d_fitter->setSilent(true);
    QVector<long> curveKeysBefore;
    if (d_graph) {
        curveKeysBefore.reserve(d_graph->curves());
        for (int i = 0; i < d_graph->curves(); ++i)
            curveKeysBefore.append(d_graph->curveKey(i));
    }
    QVariantMap fitSettings = d_fitter->settings();
    // The graph may have been made only now, from the worksheet.
    const ScopedMultiLayerUndoStep newGraphStep(
            (d_graph && !isStepIter) ? d_graph->multiLayerParent() : nullptr, tr("Fit Curve"));
    d_fitter->fit();
    if (!self || !d_fitter)
        return false;
    if (d_fitter->results().empty() || !(d_fitter->chiSquare() >= 0.0)) {
        // There is no result: the start values stay in the table for another try.
        if (lblFitStatus)
            lblFitStatus->setText(tr("Fit failed"));
        // In the other states Fit::fit() has told the reason already.
        if ((d_fitter->convergenceState() == Fit::Failed || isStepIter)
            && !d_fitter->formulaErrorShown()
            && (!app || !app->isHeadlessMode())
            && !(qApp && qApp->property("torigraph_noninteractive").toBool())) {
            const QStringList reasons = QStringList(d_fitter->convergenceMessage())
                    + d_fitter->fitNotes();
            SafeModal::warning(msgParent.data(), tr("Fit Warning"),
                               reasons.join(QLatin1Char('\n')).trimmed());
            if (!self)
                return false;
        }
        delete d_fitter;
        d_fitter = 0;
        activeFitter = nullptr;
        rollbackCreatedPlot();
        return false;
    }
    // F11: remember the built-in model for the "Recently used" list
    if (!isStepIter && boxUseBuiltIn->isChecked()
        && (categoryBox->currentRow() == 1 || categoryBox->currentRow() >= 4)
        && funcBox->currentItem()) {
        recordRecentModel(funcBox->currentItem()->text());
        refreshRecentModelsBox();
    }
    auto removeTrackedResultBox = [this](Graph *g, QPoint *outPrevOrigin,
                                       bool *outWasUserMoved) -> bool {
        if (outWasUserMoved)
            *outWasUserMoved = false;
        if (!g || (!d_result_box && d_result_box_key < 0))
            return false;
        if (d_result_box_graph && d_result_box_graph != g) {
            d_result_box = nullptr;
            d_result_box_graph = nullptr;
            d_result_box_key = -1;
            return false;
        }
        for (int key : g->textMarkerKeys()) {
            Legend *mrk = g->textMarker(key);
            if ((d_result_box && mrk == d_result_box) || (d_result_box_key >= 0 && key == d_result_box_key)) {
                if (outPrevOrigin && mrk)
                    *outPrevOrigin = mrk->origin();
                if (outWasUserMoved && mrk)
                    *outWasUserMoved = (mrk->autoCalloutMark() == Legend::AutoCalloutMark::User);
                g->setSelectedMarker(key, false);
                g->removeMarker();
                d_result_box = nullptr;
                d_result_box_key = -1;
                return true;
            }
        }
        d_result_box = nullptr;
        d_result_box_key = -1;
        return false;
    };
    if (summaryOnGraphBox && summaryOnGraphBox->isChecked() && d_graph && !d_fitter->results().empty()
        && d_fitter->chiSquare() >= 0.0) {
        QPoint prevOrigin;
        bool wasUserMoved = false;
        const bool hadPrev = removeTrackedResultBox(d_graph.data(), &prevOrigin, &wasUserMoved);
        Legend *insertedBox = d_fitter->insertFitSummaryBoxOnGraph();
        const QVector<int> keysAfter = d_graph->textMarkerKeys();
        if (insertedBox) {
            d_result_box = insertedBox;
            d_result_box_graph = d_graph;
            for (int k : keysAfter) {
                if (d_graph->textMarker(k) == insertedBox) {
                    d_result_box_key = k;
                    break;
                }
            }
            if (hadPrev && wasUserMoved) {
                d_result_box->setOrigin(prevOrigin);
                d_result_box->setAutoCalloutMark(Legend::AutoCalloutMark::User);
                d_graph->replot();
            }
        } else if (!keysAfter.isEmpty()) {
            d_result_box_key = keysAfter.last();
            d_result_box = d_graph->textMarker(d_result_box_key);
            d_result_box_graph = d_graph;
        }
    } else if (d_graph) {
        if (removeTrackedResultBox(d_graph.data(), nullptr, nullptr))
            d_graph->replot();
    }
    if (!isStepIter && !d_fitter->converged() && (!app || !app->isHeadlessMode())
        && !(qApp && qApp->property("torigraph_noninteractive").toBool())) {
        registerFitDialogJapaneseStrings();
        SafeModal::warning(msgParent.data(), tr("Fit Warning"),
                           tr("The fit did not converge.") + "\n" + d_fitter->convergenceMessage()
                                   + "\n\n"
                                   + tr("The curve and parameters shown are the last iterate. "
                                        "Check the initial values, increase the number of "
                                        "iterations, or fix some parameters, and fit again."));
        if (!self || !d_fitter)
            return false;
    }

    auto res = d_fitter->results();
    boxParams->blockSignals(true);
    for (int i = 0; i < rows && size_t(i) < res.size(); i++) {
        if (boxParams->item(i, 1))
            boxParams->item(i, 1)->setText(
                    formatLocaleScalar(res[size_t(i)], 'g', boxPrecision->value()));
    }
    boxParams->blockSignals(false);
    if (lblFitStatus) {
        if (isStepIter)
            lblFitStatus->setText(tr("1 iteration completed"));
        else if (d_fitter->converged())
            lblFitStatus->setText(tr("Fit converged"));
        else
            lblFitStatus->setText(tr("Fit stopped before convergence"));
    }

    if (!isStepIter && app) {
        const QVariantMap themeSnapshot = captureFitThemeSettings();
        RecalcManager::recordLastAnalysisTool(QStringLiteral("NLFit"), themeSnapshot);
        const auto chosenRecalc =
                static_cast<RecalcManager::RecalcMode>(selectedRecalcModeInt());

        Table *srcTbl = d_graph ? RecalcManager::sourceTableForCurve(d_graph, curve)
                                : d_source_table.data();
        Table *outSheet = nullptr;
        if (chkAddResultSheet && chkAddResultSheet->isChecked() && srcTbl && !res.empty()) {
            const QString sheetTitle = builtInFuncName.isEmpty() ? boxName->text() : builtInFuncName;
            outSheet = RecalcManager::writeFitResultSheet(
                    app, srcTbl, QStringLiteral("FitNL"), sheetTitle, d_fitter->parameterNames(),
                    res, d_fitter->errors(), d_fitter->rSquare(), d_fitter->reducedChiSquare(),
                    d_fitter->degreesOfFreedom(), d_fitter->rss(), d_graph == nullptr);
        }
        if (d_graph && srcTbl && !curve.isEmpty()) {
            QStringList addedTitles;
            for (int i = 0; i < d_graph->curves(); ++i) {
                if (!curveKeysBefore.contains(d_graph->curveKey(i))) {
                    if (QwtPlotCurve *c = d_graph->curve(i))
                        addedTitles.append(c->title().text());
                }
            }
            const QString outCurveTitle =
                    addedTitles.isEmpty() ? QString() : addedTitles.first();
            const QStringList extraCurveTitles =
                    (addedTitles.size() > 1) ? addedTitles.mid(1) : QStringList();
            if (!outCurveTitle.isEmpty()) {
                auto populateCommonParams = [&](QVariantMap &lp) {
                    if (isAutoFullRange) {
                        lp.insert(QStringLiteral("autoRange"), true);
                    } else {
                        lp.insert(QStringLiteral("xFrom"), start);
                        lp.insert(QStringLiteral("xTo"), end);
                    }
                    lp.insert(QStringLiteral("color"), btnColor->color().name());
                    lp.insert(QStringLiteral("generateFunction"),
                              generatePointsBtn ? generatePointsBtn->isChecked() : true);
                    lp.insert(QStringLiteral("points"),
                              generatePointsBox ? generatePointsBox->value() : app->fitPoints);
                    lp.insert(QStringLiteral("scaleErrors"),
                              scaleErrorsBox ? scaleErrorsBox->isChecked()
                                             : app->fit_scale_errors);
                    lp.insert(QStringLiteral("confBand"),
                              confBandBox && confBandBox->isChecked());
                    lp.insert(QStringLiteral("predBand"),
                              predBandBox && predBandBox->isChecked());
                    lp.insert(QStringLiteral("confLevel"), 0.95);
                    if (d_fitter->converged() && std::isfinite(d_fitter->rSquare()))
                        fitSettings.insert(QStringLiteral("r2"), d_fitter->rSquare());
                    lp.insert(QStringLiteral("fit"), fitSettings);
                };
                auto registerFitLink = [&](RecalcManager::OpType opType, const QVariantMap &lp) {
                    RecalcManager *rm = RecalcManager::instance(app);
                    const int linkId = rm->registerLink(app, d_graph, srcTbl, curve, outCurveTitle,
                                                        opType, lp, outSheet, chosenRecalc);
                    if (linkId > 0) {
                        rm->setLinkExtraCurveTitles(linkId, extraCurveTitles);
                        if (summaryOnGraphBox && summaryOnGraphBox->isChecked()
                            && d_result_box_key >= 0 && d_result_box_graph == d_graph) {
                            rm->setLinkSummaryMarkerId(linkId, d_result_box_key);
                        }
                    }
                };

                if (chosenRecalc == RecalcManager::Disabled) {
                    if (outSheet) {
                        RecalcManager::instance(app)->markStaticResultTable(
                                srcTbl, outSheet,
                                builtInFuncName.isEmpty() ? boxName->text() : builtInFuncName);
                    }
                } else if (auto *pf = dynamic_cast<PolynomialFit *>(d_fitter)) {
                    QVariantMap lp;
                    lp.insert(QStringLiteral("order"), polynomOrderBox->value());
                    populateCommonParams(lp);
                    registerFitLink((dynamic_cast<LinearFit *>(pf) != nullptr)
                                            ? RecalcManager::OpLinearFit
                                            : RecalcManager::OpPolyFit,
                                    lp);
                } else if (auto *mpf = dynamic_cast<MultiPeakFit *>(d_fitter)) {
                    QVariantMap lp;
                    lp.insert(QStringLiteral("profile"), int(mpf->profile()));
                    lp.insert(QStringLiteral("peaks"), mpf->peaks());
                    lp.insert(QStringLiteral("peakCurves"),
                              (mpf->peaks() > 1) && app->generatePeakCurves);
                    populateCommonParams(lp);
                    registerFitLink(RecalcManager::OpMultiPeakFit, lp);
                } else if (useBuiltInCat && !builtInFuncName.isEmpty()) {
                    QVariantMap lp;
                    lp.insert(QStringLiteral("model"), builtInFuncName);
                    if (!NonLinearFit::builtInModelNames().contains(builtInFuncName)) {
                        lp.insert(QStringLiteral("formula"), d_fitter->formula());
                        lp.insert(QStringLiteral("paramNames"), d_fitter->parameterNames());
                    }
                    populateCommonParams(lp);
                    registerFitLink(RecalcManager::OpNonLinearBuiltIn, lp);
                } else if (outSheet) {
                    RecalcManager::instance(app)->markStaticResultTable(
                            srcTbl, outSheet,
                            builtInFuncName.isEmpty() ? boxName->text() : builtInFuncName);
                }
            }
        } else if (srcTbl && outSheet) {
            RecalcManager::instance(app)->markStaticResultTable(
                    srcTbl, outSheet, builtInFuncName.isEmpty() ? boxName->text() : builtInFuncName);
        }
    }
    return true;
}

void FitDialog::initXFunctionHeaderBar(QVBoxLayout *mainLayout)
{
    if (!mainLayout)
        return;

    d_xf_header_bar = new QFrame(this);
    d_xf_header_bar->setObjectName(QStringLiteral("FitXFuncHeaderBar"));
    d_xf_header_bar->setAccessibleName(tr("X-Function Dialog Header"));
    d_xf_header_bar->setFrameShape(QFrame::StyledPanel);

    QHBoxLayout *row = new QHBoxLayout(d_xf_header_bar);
    row->setContentsMargins(6, 4, 6, 4);
    row->setSpacing(6);

    QLabel *lblTheme = new QLabel(tr("Dialog Theme:"), d_xf_header_bar);
    d_theme_combo = new QComboBox(d_xf_header_bar);
    d_theme_combo->setObjectName(QStringLiteral("xfThemeCombo_NLFit"));
    d_theme_combo->setAccessibleName(tr("Dialog Theme"));
    d_theme_combo->setMinimumWidth(190);

    QPushButton *btnSave = new QPushButton(tr("Save..."), d_xf_header_bar);
    btnSave->setObjectName(QStringLiteral("xfSaveThemeBtn_NLFit"));
    btnSave->setAccessibleName(tr("Save Dialog Theme"));
    btnSave->setAutoDefault(false);

    QPushButton *btnManage = new QPushButton(tr("Manage..."), d_xf_header_bar);
    btnManage->setObjectName(QStringLiteral("xfManageThemeBtn_NLFit"));
    btnManage->setAccessibleName(tr("Manage Dialog Themes"));
    btnManage->setAutoDefault(false);

    QLabel *lblRecalc = new QLabel(tr("Recalculate:"), d_xf_header_bar);
    d_recalc_combo = new QComboBox(d_xf_header_bar);
    d_recalc_combo->setObjectName(QStringLiteral("xfRecalcCombo_NLFit"));
    d_recalc_combo->setAccessibleName(tr("Recalculate"));
    d_recalc_combo->addItem(tr("Auto"), static_cast<int>(RecalcManager::Auto));
    d_recalc_combo->addItem(tr("Manual"), static_cast<int>(RecalcManager::Manual));
    d_recalc_combo->addItem(tr("None"), static_cast<int>(RecalcManager::Disabled));

    if (ApplicationWindow *app = qobject_cast<ApplicationWindow *>(this->parent())) {
        if (RecalcManager *rm = RecalcManager::existing(app)) {
            const int rIdx = d_recalc_combo->findData(static_cast<int>(rm->recalcMode()));
            if (rIdx >= 0)
                d_recalc_combo->setCurrentIndex(rIdx);
        }
    }

    row->addWidget(lblTheme);
    row->addWidget(d_theme_combo, 1);
    row->addWidget(btnSave);
    row->addWidget(btnManage);
    row->addSpacing(12);
    row->addWidget(lblRecalc);
    row->addWidget(d_recalc_combo);

    refreshThemeCombo();
    connect(d_theme_combo, qOverload<int>(&QComboBox::activated), this, [this](int idx) {
        if (!d_theme_combo || idx <= 0)
            return;
        const QString name = d_theme_combo->itemData(idx).toString();
        const QVariantMap s = DialogThemeManager::loadTheme(QStringLiteral("NLFit"), name);
        if (!s.isEmpty())
            applyFitThemeSettings(s);
    });
    connect(btnSave, &QPushButton::clicked, this, [this]() {
        QPointer<FitDialog> self(this);
        bool ok = false;
        const QString name = SafeModal::getText(this, tr("Save Dialog Theme"),
                                                tr("Theme name:"), QLineEdit::Normal,
                                                QString(), &ok);
        if (!self || !ok || name.trimmed().isEmpty())
            return;
        DialogThemeManager::saveTheme(QStringLiteral("NLFit"), name.trimmed(),
                                      captureFitThemeSettings());
        refreshThemeCombo();
        const int idx = d_theme_combo->findData(name.trimmed());
        if (idx >= 0)
            d_theme_combo->setCurrentIndex(idx);
    });
    connect(btnManage, &QPushButton::clicked, this, [this]() {
        QPointer<FitDialog> self(this);
        DialogThemeManager::showManageThemesDialog(this, QStringLiteral("NLFit"));
        if (!self)
            return;
        refreshThemeCombo();
    });

    mainLayout->addWidget(d_xf_header_bar);
}

void FitDialog::refreshThemeCombo()
{
    if (!d_theme_combo)
        return;
    QSignalBlocker blk(d_theme_combo);
    d_theme_combo->clear();
    d_theme_combo->addItem(tr("<Dialog Default>"), QString());
    for (const QString &name : DialogThemeManager::themeNames(QStringLiteral("NLFit")))
        d_theme_combo->addItem(name, name);
}

int FitDialog::selectedRecalcModeInt() const
{
    if (!d_recalc_combo)
        return static_cast<int>(RecalcManager::Auto);
    return d_recalc_combo->currentData().toInt();
}

QVariantMap FitDialog::captureFitThemeSettings() const
{
    QVariantMap m;
    m.insert(QStringLiteral("recalcMode"), selectedRecalcModeInt());
    if (categoryBox)
        m.insert(QStringLiteral("categoryRow"), categoryBox->currentRow());
    if (funcBox && funcBox->currentItem())
        m.insert(QStringLiteral("functionName"), funcBox->currentItem()->text());
    if (boxAlgorithm)
        m.insert(QStringLiteral("algorithm"), boxAlgorithm->currentIndex());
    if (boxPoints)
        m.insert(QStringLiteral("points"), boxPoints->value());
    if (boxTolerance)
        m.insert(QStringLiteral("tolerance"), boxTolerance->text());
    if (scaleErrorsBox)
        m.insert(QStringLiteral("scaleErrors"), scaleErrorsBox->isChecked());
    return m;
}

void FitDialog::applyFitThemeSettings(const QVariantMap &settings)
{
    if (settings.contains(QStringLiteral("recalcMode")) && d_recalc_combo) {
        const int idx = d_recalc_combo->findData(settings.value(QStringLiteral("recalcMode")).toInt());
        if (idx >= 0)
            d_recalc_combo->setCurrentIndex(idx);
    }
    if (settings.contains(QStringLiteral("categoryRow")) && categoryBox) {
        const int row = settings.value(QStringLiteral("categoryRow")).toInt();
        if (row >= 0 && row < categoryBox->count())
            categoryBox->setCurrentRow(row);
    }
    const QString fn = settings.value(QStringLiteral("functionName")).toString();
    // The saved category lists the function itself; jumpToModel() knows only the built-in models.
    const QList<QListWidgetItem *> hits = funcBox->findItems(fn, Qt::MatchExactly);
    if (!hits.isEmpty())
        funcBox->setCurrentItem(hits.first());
    else if (!fn.isEmpty())
        jumpToModel(fn);
    if (settings.contains(QStringLiteral("algorithm")) && boxAlgorithm) {
        const int alg = settings.value(QStringLiteral("algorithm")).toInt();
        if (alg >= 0 && alg < boxAlgorithm->count())
            boxAlgorithm->setCurrentIndex(alg);
    }
    if (settings.contains(QStringLiteral("points")) && boxPoints)
        boxPoints->setValue(settings.value(QStringLiteral("points")).toInt());
    if (settings.contains(QStringLiteral("tolerance")) && boxTolerance)
        boxTolerance->setText(settings.value(QStringLiteral("tolerance")).toString());
    if (settings.contains(QStringLiteral("scaleErrors")) && scaleErrorsBox)
        scaleErrorsBox->setChecked(settings.value(QStringLiteral("scaleErrors")).toBool());
}

void FitDialog::fitBuiltInFunction(const QString &function, double *initVal)
{
    ApplicationWindow *app = (ApplicationWindow *)this->parent();
    auto safeInv = [](double v, double fallback) -> double {
        return (std::isfinite(v) && std::abs(v) > 1e-300) ? (1.0 / v) : fallback;
    };
    if (function == "ExpDecay1") {
        initVal[1] = safeInv(initVal[1], 1.0);
        d_fitter = new ExponentialFit(app, d_graph);
    } else if (function == "ExpGrowth") {
        initVal[1] = -safeInv(initVal[1], 1.0);
        d_fitter = new ExponentialFit(app, d_graph, true);
    } else if (function == "ExpDecay2") {
        initVal[1] = safeInv(initVal[1], 1.0);
        initVal[3] = safeInv(initVal[3], 1.0);
        d_fitter = new TwoExpFit(app, d_graph);
    } else if (function == "ExpDecay3") {
        initVal[1] = safeInv(initVal[1], 1.0);
        initVal[3] = safeInv(initVal[3], 1.0);
        initVal[5] = safeInv(initVal[5], 1.0);
        d_fitter = new ThreeExpFit(app, d_graph);
    } else if (function == "Boltzmann")
        d_fitter = new SigmoidalFit(app, d_graph);
    else if (function == "GaussAmp") {
        if (polynomOrderBox->value() > 1)
            d_fitter = new MultiPeakFit(app, d_graph, MultiPeakFit::GaussAmp,
                                        polynomOrderBox->value());
        else
            d_fitter = new GaussAmpFit(app, d_graph);
    } else if (function == "Gauss")
        d_fitter = new MultiPeakFit(app, d_graph, MultiPeakFit::Gauss, polynomOrderBox->value());
    else if (function == "Lorentz")
        d_fitter = new MultiPeakFit(app, d_graph, MultiPeakFit::Lorentz, polynomOrderBox->value());
    else if (function == "PseudoVoigt")
        d_fitter = new MultiPeakFit(app, d_graph, MultiPeakFit::PseudoVoigt,
                                    polynomOrderBox->value());
    else if (function == "PearsonVII" && categoryBox->currentRow() == 1)
        d_fitter = new MultiPeakFit(app, d_graph, MultiPeakFit::PearsonVII,
                                    polynomOrderBox->value());
    else if (function == "Polynomial")
        d_fitter = new PolynomialFit(app, d_graph, polynomOrderBox->value());
    else {
        NonLinearFit *nlf = new NonLinearFit(app, d_graph);
        if (!nlf->setBuiltInModel(function)) {
            nlf->setParametersList(QStringList() << "A" << "xc" << "w" << "y0");
            nlf->setFormula(boxFunction->toPlainText());
        }
        d_fitter = nlf;
    }

    if (function != "Polynomial" && d_fitter)
        d_fitter->setInitialGuesses(initVal);
}

QString FitDialog::expandUserFunctions(const QString &rawFormula, const QStringList &names,
                                       const QStringList &defs, const QStringList &parameters)
{
    if (rawFormula.trimmed().isEmpty())
        return rawFormula;
    const int n = qMin(names.size(), defs.size());
    if (n <= 0)
        return rawFormula;

    auto extractRhs = [](const QString &def, const QString &name) -> QString {
        const int eqPos = definitionEqualSign(def, name);
        if (eqPos >= 0)
            return def.mid(eqPos + 1).trimmed();
        for (int idx = 0; idx < def.size(); ++idx) {
            if (def[idx] != QLatin1Char('='))
                continue;
            const QChar prev = (idx > 0) ? def[idx - 1] : QChar();
            const QChar next = (idx + 1 < def.size()) ? def[idx + 1] : QChar();
            if (prev == QLatin1Char('<') || prev == QLatin1Char('>') || prev == QLatin1Char('!')
                || prev == QLatin1Char('=') || next == QLatin1Char('='))
                continue;
            return def.mid(idx + 1).trimmed();
        }
        return def.trimmed();
    };

    struct HelperFunc {
        QString name;
        QString rhs;
        QRegularExpression wordRe;
    };

    QVector<HelperFunc> helpers;
    helpers.reserve(n);
    QSet<QString> seenNames;
    for (int i = 0; i < n; ++i) {
        const QString name = names[i].trimmed();
        if (name.isEmpty() || seenNames.contains(name) || parameters.contains(name))
            continue;
        const QString rhs = extractRhs(defs[i], name);
        if (rhs.isEmpty())
            continue;
        seenNames.insert(name);
        HelperFunc hf;
        hf.name = name;
        hf.rhs = rhs;
        hf.wordRe = QRegularExpression(QStringLiteral("\\b") + QRegularExpression::escape(name)
                                       + QStringLiteral("\\b"));
        helpers.push_back(std::move(hf));
    }

    const int m = helpers.size();
    if (m <= 0)
        return rawFormula;

    // Post-order DFS emits dependencies before dependents even on diamond references,
    // while state[u] == 1 (visiting) breaks cycles in O(1).
    const int maxDepth = qMax(16, m);
    QVector<int> state(m, 0); // 0 = unvisited, 1 = visiting, 2 = visited
    QString prefixDefs;

    auto visit = [&](auto &self, int u, int depth) -> void {
        if (state[u] != 0)
            return;
        state[u] = 1;
        if (depth < maxDepth) {
            const QString &uRhs = helpers[u].rhs;
            for (int v = 0; v < m; ++v) {
                if (v == u || state[v] != 0)
                    continue;
                if (helpers[v].wordRe.match(uRhs).hasMatch())
                    self(self, v, depth + 1);
            }
        }
        state[u] = 2;
        prefixDefs.append(QString("%1=%2\n").arg(helpers[u].name, helpers[u].rhs));
    };

    for (int i = 0; i < m; ++i) {
        if (state[i] == 0 && helpers[i].wordRe.match(rawFormula).hasMatch())
            visit(visit, i, 0);
    }

    if (prefixDefs.isEmpty())
        return rawFormula;
    return prefixDefs + rawFormula;
}

bool FitDialog::containsUserFunctionName(const QString &function)
{
    for (const QString &fn : d_user_function_names) {
        const QString trimmed = fn.trimmed();
        if (trimmed.isEmpty())
            continue;
        QRegularExpression re(QStringLiteral("\\b") + QRegularExpression::escape(trimmed)
                              + QStringLiteral("\\b"));
        if (re.match(function).hasMatch())
            return true;
    }

    return false;
}

bool FitDialog::validInitialValues()
{
    QPointer<FitDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    for (int i = 0; i < boxParams->rowCount(); i++) {
        QTableWidgetItem *valItem = boxParams->item(i, 1);
        if (!valItem || valItem->text().trimmed().isEmpty()) {
            SafeModal::critical(msgParent.data(), tr("Input error"),
                                tr("Please enter initial guesses for your parameters!"));
            if (self)
                boxParams->setCurrentCell(i, 1);
            return false;
        }

        double val = 0.0;
        QString errMsg;
        if (!evalScalarExpr(valItem->text(), &val, &errMsg)) {
            SafeModal::critical(msgParent.data(), tr("Initial guess error"), errMsg);
            if (self)
                boxParams->setCurrentCell(i, 1);
            return false;
        }
    }
    return true;
}

void FitDialog::changeDataRange()
{
    if (!d_graph)
        return;
    double start = d_graph->selectedXStartValue();
    double end = d_graph->selectedXEndValue();
    setRangeBoundsExact(qMin(start, end), qMax(start, end));
}

void FitDialog::setSrcTables(QList<MyWidget *> *tables)
{
    tableNamesBox->clear();
    d_src_table.clear();
    if (!tables || tables->isEmpty()) {
        delete tables;
        tableNamesBox->addItem(tr("No data tables"));
        colNamesBox->clear();
        colNamesBox->addItem(tr("No data tables"));
        return;
    }

    for (MyWidget *mw : *tables) {
        if (mw) {
            d_src_table.append(mw);
            tableNamesBox->addItem(mw->objectName());
        }
    }
    delete tables;

    if (d_src_table.isEmpty()) {
        tableNamesBox->addItem(tr("No data tables"));
        colNamesBox->clear();
        colNamesBox->addItem(tr("No data tables"));
        return;
    }

    const QString curveTitle = boxCurve->currentText();
    int bestIdx = -1;
    int bestLen = -1;
    for (int i = 0; i < tableNamesBox->count(); ++i) {
        const QString tName = tableNamesBox->itemText(i);
        if (!tName.isEmpty() && curveTitle.startsWith(tName + QLatin1Char('_'))
            && tName.length() > bestLen) {
            bestLen = tName.length();
            bestIdx = i;
        }
    }
    if (bestIdx >= 0)
        tableNamesBox->setCurrentIndex(bestIdx);
    selectSrcTable(tableNamesBox->currentIndex());
}

void FitDialog::selectSrcTable(int tabnr)
{
    colNamesBox->clear();

    if (tabnr >= 0 && tabnr < d_src_table.count()) {
        if (MyWidget *mw = d_src_table.at(tabnr).data()) {
            if (Table *t = qobject_cast<Table *>(mw))
                colNamesBox->addItems(t->colNames());
        }
    }
}

void FitDialog::yErrorSourceChanged(int index)
{
    if (index == Fit::CustomErrors || index == 4 || index == 6) {
        tableNamesBox->setEnabled(true);
        colNamesBox->setEnabled(true);
    } else {
        tableNamesBox->setEnabled(false);
        colNamesBox->setEnabled(false);
    }
}

void FitDialog::selectRangeOnGraph()
{
    if (!d_graph)
        return;
    if (ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent())) {
        if (MultiLayer *ml = d_graph->multiLayerParent()) {
            app->activateSubWindow(ml);
            ml->setActiveGraph(d_graph.data());
        }
        app->showRangeSelectors();
    }
}

void FitDialog::closeEvent(QCloseEvent *e)
{
    clearPreviewCurve();
    e->accept();
}

void FitDialog::reject()
{
    // QDialog::reject() only hides the dialog, so Esc skipped closeEvent(): the preview
    // curve stayed and "Paste Parameters to Plot" never showed the legend. Route it
    // through close() like the Close buttons.
    if (isVisible())
        close();
    else
        QDialog::reject();
}

void FitDialog::enableApplyChanges(int)
{
    btnApply->setEnabled(true);
}

void FitDialog::deleteFitCurves()
{
    if (!d_graph)
        return;
    // A-2: one Undo step brings the fit curves back (the fit itself is undoable as well)
    MultiLayer *ml = d_graph->multiLayerParent();
    QUndoStack *us = ml ? ml->undoStack() : nullptr;
    const QString before = ml ? ml->captureUndoSnapshot() : QString();
    const int countBefore = us ? us->count() : 0;
    const int indexBefore = us ? us->index() : 0;
    d_graph->deleteFitCurves();
    if (ml && !before.isEmpty() && !ml->isRestoringSnapshot()
        && (!us || (us->count() == countBefore && us->index() == indexBefore))
        && ml->captureUndoSnapshot() != before)
        ml->pushUndoSnapshot(tr("Delete Fit Curves"), before);
    boxCurve->clear();
    boxCurve->addItems(d_graph->analysableCurvesList());
}

void FitDialog::resetFunction()
{
    boxName->clear();
    boxParam->clear();
    editBox->clear();
}
