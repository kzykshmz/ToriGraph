/***************************************************************************
    File                 : ConfigDialog.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Preferences dialog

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
#ifndef ConfigDialog_H
#define ConfigDialog_H

#include <QDialog>
#include <QCheckBox>

class QGroupBox;
class QPushButton;
class QTabWidget;
class QStackedWidget;
class QWidget;
class QComboBox;
class QSpinBox;
class QLabel;
class QRadioButton;
class QListWidget;
class ColorButton;

#ifndef TS_PATH
#define TS_PATH (qApp->applicationDirPath() + "/translations")
#endif

//! Preferences dialog
class ConfigDialog : public QDialog
{
    Q_OBJECT

public:
    //! Constructor
    /**
     * \param parent parent widget (must be the application window!=
     * \param fl window flags
     */
    ConfigDialog(QWidget *parent, Qt::WindowFlags fl = Qt::Widget);

public slots:
    virtual void languageChange();
    void insertLanguagesList();

    void accept() override;
    void apply();
    void done(int r) override;

    void setCurrentPage(int index);
    void setColumnSeparator(const QString &sep);
    // table colors
    void pickBgColor();
    void pickTextColor();
    void pickHeaderColor();

    // table fonts
    void pickTextFont();
    void pickHeaderFont();

    // graph fonts
    void pickAxesFont();
    void pickNumbersFont();
    void pickLegendFont();
    void pickTitleFont();

    void enableScaleFonts();
    void showFrameWidth(bool ok);

    // (application font / workspace / panel colors were removed, C5-3)

    // 2D curves
    int curveStyle();

    void pickDataMaxColor();
    void pickDataMinColor();
    void pick3DBackgroundColor();
    void pickMeshColor();
    void pickGridColor();
    void pick3DAxesColor();
    void pick3DNumbersColor();
    void pick3DLabelsColor();
    void pick3DTitleFont();
    void pick3DNumbersFont();
    void pick3DAxesFont();

    // Fitting
    void showPointsBox(bool);

    void switchToLanguage(int param);

private slots:
    //! Update the decimal separator preview
    void updateDecSepPreview();
    void checkForUpdatesFromDialog();

private:
    bool applySettings();
    //! The four default graph font buttons show what they hold (typeface and pt).
    void updatePlotFontButtons();
    int d_pendingLanguageIdx = -1;
    void initPlotsPage();
    void initAppPage();
    void initCurvesPage();
    void initPlots3DPage();
    void initTablesPage();
    void initConfirmationsPage();
    void initFittingPage();

    QFont textFont, headerFont, axesFont, numbersFont, legendFont, titleFont;
    QFont plot3DTitleFont, plot3DNumbersFont, plot3DAxesFont;
    QStringList plot3DColors;

    QCheckBox *boxScaleLayersOnPrint, *boxPrintCropmarks, *linearFit2PointsBox;
    QTabWidget *plotsTabWidget, *appTabWidget;
    QPushButton *btnBackground3D, *btnMesh, *btnAxes, *btnLabels, *btnNumbers;
    QPushButton *btnFromColor, *btnToColor, *btnGrid;
    QPushButton *btnTitleFnt, *btnLabelsFnt, *btnNumFnt;
    ColorButton *buttonBackground, *buttonText, *buttonHeader;
    QPushButton *buttonOk, *buttonCancel, *buttonApply;
    QPushButton *buttonTextFont, *buttonHeaderFont;
    QStackedWidget *generalDialog;
    QWidget *tables, *plotOptions, *plotTicks, *plotFonts, *confirm, *plotPrint;
    QWidget *application, *curves, *plots3D, *fitPage, *numericFormatPage;
    QPushButton *buttonAxesFont, *buttonNumbersFont, *buttonLegendFont, *buttonTitleFont;
    QCheckBox *boxSearchUpdates, *boxOrthogonal, *logBox, *plotLabelBox, *scaleErrorsBox;
    QCheckBox *boxTitle, *boxFrame, *boxPlots3D, *boxPlots2D, *boxTables, *boxNotes, *boxFolders;
    QCheckBox *boxSave, *boxBackbones, *boxAllAxes, *boxShowLegend, *boxSmoothMesh;
    QCheckBox *boxAutoscaling, *boxShowProjection, *boxMatrices, *boxScaleFonts, *boxResize,
            *boxUseGroupSeparator, *boxUseForeignSeparator, *boxConvertToTextColumn;
    QComboBox *boxMajTicks, *boxMinTicks, *boxCurveStyle, *boxSeparator, *boxLanguage,
            *boxDecimalSeparator;
    QLabel *lblUiStyle = nullptr;
    QComboBox *boxUiStyle = nullptr;
    QLabel *lblDefaultNumericFormat, *lblForeignSeparator, *lblConvertToTextColumn;
    QComboBox *boxDefaultNumericFormat;
    QLabel *boxSeparatorPreview;
    QLabel *lblTableRowHeight;
    QSpinBox *boxTableRowHeight;
    QSpinBox *boxMinutes, *boxLineWidth, *boxFrameWidth, *boxResolution, *boxMargin, *boxPrecision,
            *boxAppPrecision;
    QSpinBox *boxCurveLineWidth, *boxSymbolSize, *boxMinTicksLength, *boxMajTicksLength,
            *generatePointsBox;
    QSpinBox *boxUndoLimit;
    //! 新しい層の目盛り線の太さ (px)。0 は「枠線と同じ」
    QLabel *lblTicksLineWidth = nullptr;
    QSpinBox *boxTicksLineWidth = nullptr;
    QListWidget *itemsList;
    QLabel *labelFrameWidth, *lblLanguage, *lblPageHeader;
    QLabel *lblDecimalSeparator, *lblAppPrecision;
    QGroupBox *groupBoxConfirm;
    QGroupBox *groupBoxTableFonts, *groupBoxTableCol;
    QLabel *lblSeparator, *lblTableBackground, *lblTextColor, *lblHeaderColor;
    QLabel *lblSymbSize, *lblAxesLineWidth, *lblCurveStyle, *lblResolution, *lblPrecision;
    QGroupBox *groupBox3DFonts, *groupBox3DCol;
    QLabel *lblMargin, *lblMajTicks, *lblMajTicksLength, *lblLineWidth, *lblMinTicks,
            *lblMinTicksLength, *lblPoints, *lblPeaksColor;
    QLabel *lblNewGraphStylePreset = nullptr;
    QComboBox *boxNewGraphStylePreset = nullptr;
    //! Say on the tabs Options, Curves, Ticks and Fonts what the preset for new graphs replaces.
    QList<QLabel *> d_presetNotes;
    QLabel *addPresetNote();
    void updatePresetNotes();
    QLabel *lblDefaultCurvePalette = nullptr;
    QComboBox *boxDefaultCurvePalette = nullptr;
    QLabel *lblUndoLimit;
    QGroupBox *groupBoxFittingCurve, *groupBoxFitParameters;
    QRadioButton *samePointsBtn, *generatePointsBtn;
    QGroupBox *groupBoxMultiPeak;
    ColorButton *boxPeaksColor;
    QLabel *lblScriptingLanguage;
    QComboBox *boxScriptingLanguage;
    QCheckBox *boxAntialiasing, *boxAutoscale3DPlots, *boxTableComments;
    QCheckBox *boxDataInFront;
    QCheckBox *boxApplyFrameWidthToOpenGraphs = nullptr;
    QGroupBox *groupBoxUpdates = nullptr;
    QCheckBox *boxUpdatePreRelease = nullptr;
    class UserAssistConfigGroup *d_userAssistGroup = nullptr;
    QPushButton *btnCheckUpdatesNow = nullptr;
    //! Print tab group box of the 2D Plots page (C5-8).
    QGroupBox *groupBoxPrint = nullptr;
};

#endif // CONFIGDIALOG_H
