/***************************************************************************
    File                 : FitDialog.h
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
#ifndef FITDIALOG_H
#define FITDIALOG_H

#include "Graph.h"
#include <QPointer>

class QPushButton;
class QLineEdit;
class QComboBox;
class QStackedWidget;
class QWidget;
class QTextEdit;
class QListWidget;
class QCheckBox;
class QTableWidget;
class QSpinBox;
class QLabel;
class QRadioButton;
class QLineEdit;
class ColorButton;
class Fit;
class CustomActionDialog;
class Legend;
class QwtPlotCurve;
class Table;
class QSpinBox;
class QGroupBox;

//! Fit Wizard
class FitDialog : public QDialog
{
    Q_OBJECT

public:
    FitDialog(QWidget *parent = 0, Qt::WindowFlags fl = Qt::Widget);
    ~FitDialog() override;

    //! Puts the definitions of the functions (names, defs) used in rawFormula in front of it,
    //! except those named like one of the parameters.
    static QString expandUserFunctions(const QString &rawFormula, const QStringList &names,
                                       const QStringList &defs,
                                       const QStringList &parameters = QStringList());

    //! Folder the fit plugins are loaded from: the chosen one, or the folder fitPlugins next to the
    //! program (appDir) when none was chosen or the chosen one does not exist.
    static QString pluginFolder(const QString &chosen, const QString &appDir);

    //! Esc goes through close() so it behaves exactly like the Close buttons (C4-#12).
    void reject() override;

protected:
    //! On closing show the fit function in the plot window if that option is selected
    void closeEvent(QCloseEvent *e);
    //! Initialized the widget for the first dialog page
    void initFitPage();
    //! Initialized the widget for the second dialog page
    void initEditPage();
    //! Initialized the widget for the third dialog page
    void initAdvancedPage();

public slots:
    //! Start the actual fitting
    void accept();
    //! Add a list of user defined functions
    void addUserFunctions(const QStringList &list);
    void insertFunctionsList(const QStringList &list);
    //! Clear the list of user defined functions
    void clearUserFunctions();
    //! Clears the function editor, the parameter names and the function name
    void resetFunction();
    //! Show the fit page
    void showFitPage();
    //! Show the edit function page
    void showEditPage();
    //! Show the advanced options page
    void showAdvancedPage();
    //! Populate the functions list with functions from the given 'category'
    void showFunctionsList(int category);
    //! Populate the functions list with functions from MyParser
    void showParseFunctions();
    //! Populate the functions list with user-defined functions
    void showUserFunctions();
    //! Load the fit plugins
    void loadPlugins();
    //! Populate the expression text box according to the given function
    void showExpression(int function);
    //! Paste the expression of the current function into the editing text box
    void pasteExpression();
    //! Paste the name of the current function into the editing text box
    void pasteFunctionName();
    //! Toggle between predefined function and function editing
    void setFunction(bool ok);
    //! Save the user-defined function
    void saveUserFunction();
    //! Remove a user-defined function
    void removeUserFunction();
    //! Populate the list of build-in function names
    void setBuiltInFunctionNames();
    //! Populate the list of build-in function
    void setBuiltInFunctions();
    //! Check whether the given function contains a user-defined function
    bool containsUserFunctionName(const QString &function);
    //! Set the graph that is to be fitted
    void setGraph(Graph *g);
    //! Populate worksheet input mode directly from a Table without creating a temp graph (A-05)
    void setSourceTable(Table *t = nullptr);
    //! Recompute initial parameter guesses for the active curve or worksheet selection
    void autoGuessInitialValues();
    //! Perform a single fit iteration (step-by-step fitting, A-05)
    void fitOneIteration();
    //! Read the range of curve 'curveName' and set the from/to fields
    void activateCurve(const QString &curveName);
    //! Let the user select the Plugin folder
    void choosePluginsFolder();
    //! Check the validity of the initial values
    bool validInitialValues();
    //! Read the selected data range from the graph
    void changeDataRange();
    //! Fit using a built-in function
    void fitBuiltInFunction(const QString &function, double *initVal);

    //! Populate the list of tables containing data displayed in the corresponding graph
    void setSrcTables(QList<MyWidget *> *tables);
    //! Select a table from the source tables list
    void selectSrcTable(int tabnr);
    //! Enable/disable widgets for selection of custom error source.
    void yErrorSourceChanged(int index);
    //! Enable the X points spin box
    void showPointsBox(bool);
    //! Display the parameters table
    void showParametersTable();
    //! Display the covariance matrix
    void showCovarianceMatrix();
    //! Display the residual plot window
    void showResidualPlot();
    //! Run nonparametric / wild bootstrap confidence intervals
    void showBootstrapDialog();
    //! Refresh or clear the live initial-guess preview curve on d_graph
    void updateLivePreview();

    //! Applies the user changes to the numerical format of the output results
    void applyChanges();

    //! Deletes the result fit curves from the plot
    void deleteFitCurves();

private slots:
    //! Enable the "Apply" button
    void enableApplyChanges(int = 0);
    //! Activate graph range selector tool for From/To x bounds
    void selectRangeOnGraph();
    //! Collapse or expand custom function editor depending on selected category
    void updateCustomEditPaneVisibility();
    void onInputTableChanged(int idx);
    void onInputColumnOrRowChanged();

signals:
    void clearFunctionsList();
    void saveFunctionsList(const QStringList &);

public:
    //! Selects a built-in model by name (search box); returns false when not found
    bool jumpToModel(const QString &entry);

    //! F11: most recently used built-in models (newest first, at most kMaxRecentModels)
    static constexpr int kMaxRecentModels = 8;
    static QStringList recentModels();
    static void recordRecentModel(const QString &modelName);
    static void clearRecentModels();
    QComboBox *recentModelsBox() const { return recentModelBox; }
    //! Selects a model from the recent list (any built-in category); false when unknown
    bool selectRecentModel(const QString &modelName);

private:
    void initXFunctionHeaderBar(QVBoxLayout *mainLayout);
    void refreshThemeCombo();
    QVariantMap captureFitThemeSettings() const;
    void applyFitThemeSettings(const QVariantMap &settings);
    int selectedRecalcModeInt() const;
    void clearPreviewCurve();
    void refreshRecentModelsBox();
    void setRangeBoundsExact(double lo, double hi);
    bool resolveEffectiveRange(double *outFrom, double *outTo, QString *outErr = nullptr) const;
    bool performFit(int maxIterationsOverride);
    void updateTableModeUi();
    //! A worksheet with details of the fit, which a recalculation does not update: it is marked
    //! as out of date once the data change.
    void markStaticResult(Table *result);
    QLineEdit *modelSearchBox = nullptr;
    QComboBox *recentModelBox = nullptr;

    Fit *d_fitter;
    int d_accept_depth = 0;
    QPointer<Graph> d_graph;
    QPointer<Table> d_source_table;
    double d_exact_from = 0.0;
    double d_exact_to = 0.0;
    QString d_default_from_text;
    QString d_default_to_text;
    QGroupBox *gbTableInput = nullptr;
    QComboBox *inputTableBox = nullptr;
    QComboBox *inputXColBox = nullptr;
    QComboBox *inputYColBox = nullptr;
    QSpinBox *rowFromSpin = nullptr;
    QSpinBox *rowToSpin = nullptr;
    QCheckBox *chkPlotFitCurve = nullptr;
    QCheckBox *chkAddResultSheet = nullptr;
    QPushButton *btnAutoGuess = nullptr;
    QPushButton *btnOneIter = nullptr;
    QLabel *lblFitStatus = nullptr;
    QLabel *lblCurveRow = nullptr;
    Legend *d_result_box = nullptr;
    QPointer<Graph> d_result_box_graph;
    int d_result_box_key = -1;
    QwtPlotCurve *d_preview_curve = nullptr;
    QStringList d_user_functions, d_user_function_names, d_user_function_params;
    QStringList d_built_in_function_names, d_built_in_functions;
    QStringList d_plugin_function_names, d_plugin_functions, d_plugin_files_list, d_plugin_params;
    QList<QPointer<MyWidget>> d_src_table;

    QCheckBox *boxUseBuiltIn;
    QStackedWidget *tw;
    QPushButton *buttonOk;
    QPushButton *buttonCancel1;
    QPushButton *buttonCancel2;
    QPushButton *buttonCancel3;
    QPushButton *buttonAdvanced;
    QPushButton *buttonClear;
    QPushButton *buttonClearUsrList;
    QPushButton *buttonPlugins;
    QPushButton *btnBack;
    QComboBox *boxCurve;
    QComboBox *boxAlgorithm;
    QTableWidget *boxParams;
    QLineEdit *boxFrom;
    QLineEdit *boxTo;
    QLineEdit *boxTolerance;
    QSpinBox *boxPoints, *generatePointsBox, *boxPrecision, *polynomOrderBox;
    QWidget *fitPage, *editPage, *advancedPage;
    QTextEdit *editBox, *explainBox, *boxFunction;
    QListWidget *categoryBox, *funcBox;
    QLineEdit *boxName, *boxParam;
    QLabel *lblFunction, *lblPoints, *polynomOrderLabel;
    QPushButton *btnAddFunc, *btnDelFunc, *btnContinue, *btnApply;
    QPushButton *buttonEdit, *btnAddTxt, *btnAddName, *btnDeleteFitCurves;
    ColorButton *btnColor;
    QComboBox *boxYErrorSource, *tableNamesBox, *colNamesBox;
    QRadioButton *generatePointsBtn, *samePointsBtn;
    QPushButton *btnParamTable, *btnCovMatrix, *btnResidualPlot;
    QLineEdit *covMatrixName, *paramTableName;
    QLineEdit *boxLinearConstraints = nullptr;
    QCheckBox *plotLabelBox = nullptr, *logBox = nullptr, *scaleErrorsBox = nullptr;
    QCheckBox *confBandBox = nullptr, *predBandBox = nullptr, *summaryOnGraphBox = nullptr;
    QCheckBox *chkLivePreview = nullptr;
    QPushButton *btnBootstrapCI = nullptr;
    QPushButton *btnSelectRange = nullptr;
    QWidget *customEditPane = nullptr;
    QFrame *d_xf_header_bar = nullptr;
    QComboBox *d_theme_combo = nullptr;
    QComboBox *d_recalc_combo = nullptr;
};

#endif // FITDIALOG_H
