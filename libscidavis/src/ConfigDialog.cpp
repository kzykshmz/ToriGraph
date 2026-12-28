/***************************************************************************
    File                 : ConfigDialog.cpp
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
#include "ConfigDialog.h"
#include "ApplicationWindow.h"
#include "AutoUpdater.h"
#include "GraphInspectorDock.h"
#include "IconLoader.h"
#include "MultiLayer.h"
#include "Graph.h"
#include "Matrix.h"
#include "ColorButton.h"
#include "PlotStyleLimits.h"
#include "future/core/Project.h"
#include "I18nJapanese.h"
#include "SafeModalDialog.h"
#include "UserAssist.h"

#include <QUndoStack>
#include <QSignalBlocker>
#include <QLocale>
#include <QPushButton>
#include <QLabel>
#include <QGridLayout>
#include <QGroupBox>
#include <QFont>
#include <QTabWidget>
#include <QStackedWidget>
#include <QWidget>
#include <QComboBox>
#include <QSpinBox>
#include <QRadioButton>
#include <QStyleFactory>
#include <QRegExp>
#include <QPointer>
#include <QTranslator>
#include <QApplication>
#include <QDir>
#include <QPixmap>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QListWidget>
#include <QFontMetrics>
#include <cmath>

namespace {
void registerConfigDialogTranslationsOnce()
{
    static bool s_done = false;
    if (s_done)
        return;
    s_done = true;
    auto reg = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                  QString::fromUtf8(ja));
    };
    reg("Create a recovery copy every", "回復用コピーを自動作成する間隔");
    reg("The project file you are working on is not overwritten. A recovery copy is written to "
        "the application data folder at this interval and offered for restoring the next time "
        "ToriGraph starts after an unexpected exit.",
        "作業中のプロジェクトファイルは上書きされません。この間隔で回復用コピーをアプリケーション"
        "データフォルダに書き出し、異常終了した次の起動時に復元を提案します。");
    reg("Printing", "印刷");
}
} // namespace

ConfigDialog::ConfigDialog(QWidget *parent, Qt::WindowFlags fl) : QDialog(parent, fl)
{
    registerConfigDialogTranslationsOnce();
    // get current values from app window
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();
    auto ensureGraphFont = [](const QFont &f, double defaultPt,
                              int weight = QFont::Normal) -> QFont {
        if (f.family().trimmed().isEmpty()) {
            QFont out(QStringLiteral("Arial"));
            out.setWeight(weight);
            out.setPointSizeF(PlotStyleLimits::effectiveFontPointSizeF(f, defaultPt));
            return out;
        }
        return f;
    };
    plot3DColors = app->plot3DColors;
    plot3DTitleFont = ensureGraphFont(app->plot3DTitleFont, 14, QFont::Normal);
    plot3DNumbersFont = ensureGraphFont(app->plot3DNumbersFont, 10);
    plot3DAxesFont = ensureGraphFont(app->plot3DAxesFont, 12, QFont::Normal);
    textFont = app->tableTextFont;
    headerFont = app->tableHeaderFont;
    axesFont = ensureGraphFont(app->plotAxesFont, 14, QFont::Normal);
    numbersFont = ensureGraphFont(app->plotNumbersFont, 12);
    legendFont = ensureGraphFont(app->plotLegendFont, 10);
    titleFont = ensureGraphFont(app->plotTitleFont, 14, QFont::Normal);

    QPalette pal;
    pal.setColor(QPalette::Window, app->palette().color(QPalette::Window));

    // create the GUI
    generalDialog = new QStackedWidget();
    itemsList = new QListWidget();
    itemsList->setSpacing(10);
    itemsList->setAlternatingRowColors(true);

    initAppPage();
    initTablesPage();
    initPlotsPage();
    initPlots3DPage();
    initFittingPage();

    generalDialog->addWidget(appTabWidget);
    generalDialog->addWidget(tables);
    generalDialog->addWidget(plotsTabWidget);
    generalDialog->addWidget(plots3D);
    generalDialog->addWidget(fitPage);

    QVBoxLayout *rightLayout = new QVBoxLayout();
    lblPageHeader = new QLabel();
    QFont fnt = this->font();
    fnt.setPointSizeF(PlotStyleLimits::effectiveFontPointSizeF(fnt, 10.0) + 3.0);
    fnt.setBold(true);
    lblPageHeader->setFont(fnt);

    lblPageHeader->setPalette(pal);
    lblPageHeader->setAutoFillBackground(true);

    rightLayout->setSpacing(10);
    rightLayout->addWidget(lblPageHeader);
    rightLayout->addWidget(generalDialog);

    QHBoxLayout *topLayout = new QHBoxLayout();
    topLayout->setSpacing(5);
    topLayout->setMargin(5);
    topLayout->addWidget(itemsList, 0);
    topLayout->addLayout(rightLayout, 1);

    QHBoxLayout *bottomButtons = new QHBoxLayout();
    bottomButtons->addStretch();
    buttonApply = new QPushButton();
    buttonApply->setAutoDefault(false);
    bottomButtons->addWidget(buttonApply);

    buttonOk = new QPushButton();
    buttonOk->setAutoDefault(true);
    buttonOk->setDefault(true);
    bottomButtons->addWidget(buttonOk);

    buttonCancel = new QPushButton();
    buttonCancel->setAutoDefault(false);
    bottomButtons->addWidget(buttonCancel);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->addLayout(topLayout);
    mainLayout->addLayout(bottomButtons);

    languageChange();

    // signals and slots connections
    connect(itemsList, SIGNAL(currentRowChanged(int)), this, SLOT(setCurrentPage(int)));
    connect(buttonOk, SIGNAL(clicked()), this, SLOT(accept()));
    connect(buttonApply, SIGNAL(clicked()), this, SLOT(apply()));
    connect(buttonCancel, SIGNAL(clicked()), this, SLOT(reject()));
    connect(buttonBackground, SIGNAL(clicked()), this, SLOT(pickBgColor()));
    connect(buttonText, SIGNAL(clicked()), this, SLOT(pickTextColor()));
    connect(buttonHeader, SIGNAL(clicked()), this, SLOT(pickHeaderColor()));
    connect(buttonTextFont, SIGNAL(clicked()), this, SLOT(pickTextFont()));
    connect(buttonHeaderFont, SIGNAL(clicked()), this, SLOT(pickHeaderFont()));

    setCurrentPage(0);
}

void ConfigDialog::setCurrentPage(int index)
{
    generalDialog->setCurrentIndex(index);
    if (itemsList->currentItem())
        lblPageHeader->setText(itemsList->currentItem()->text());
}

void ConfigDialog::initTablesPage()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();
    tables = new QWidget();

    QHBoxLayout *topLayout = new QHBoxLayout();
    topLayout->setSpacing(5);

    lblSeparator = new QLabel();
    topLayout->addWidget(lblSeparator);
    boxSeparator = new QComboBox();
    boxSeparator->setEditable(true);
    topLayout->addWidget(boxSeparator);

    QString help = tr("The column separator can be customized. \nThe following special codes can "
                      "be used:\n\\t for a TAB character \n\\s for a SPACE");
    help += "\n" + tr("The separator must not contain the following characters: \n0-9eE.+-");

    boxSeparator->setWhatsThis(help);
    boxSeparator->setToolTip(help);
    lblSeparator->setWhatsThis(help);
    lblSeparator->setToolTip(help);

    groupBoxTableCol = new QGroupBox();
    QGridLayout *colorsLayout = new QGridLayout(groupBoxTableCol);

    lblTableBackground = new QLabel();
    colorsLayout->addWidget(lblTableBackground, 0, 0);
    buttonBackground = new ColorButton();
    buttonBackground->setColor(app->tableBkgdColor);
    colorsLayout->addWidget(buttonBackground, 0, 1);

    lblTextColor = new QLabel();
    colorsLayout->addWidget(lblTextColor, 1, 0);
    buttonText = new ColorButton();
    buttonText->setColor(app->tableTextColor);
    colorsLayout->addWidget(buttonText, 1, 1);

    lblHeaderColor = new QLabel();
    colorsLayout->addWidget(lblHeaderColor, 2, 0);
    buttonHeader = new ColorButton();
    buttonHeader->setColor(app->tableHeaderColor);
    colorsLayout->addWidget(buttonHeader, 2, 1);

    groupBoxTableFonts = new QGroupBox();
    QHBoxLayout *bottomLayout = new QHBoxLayout(groupBoxTableFonts);

    buttonTextFont = new QPushButton();
    bottomLayout->addWidget(buttonTextFont);
    buttonHeaderFont = new QPushButton();
    bottomLayout->addWidget(buttonHeaderFont);

    boxTableComments = new QCheckBox();
    boxTableComments->setChecked(app->d_show_table_comments);

    // Set table row height
    QHBoxLayout *tableRowHeightLayout = new QHBoxLayout();
    lblTableRowHeight = new QLabel();
    lblTableRowHeight->setText(tr("Default Row Height"));
    tableRowHeightLayout->addWidget(lblTableRowHeight);
    boxTableRowHeight = new QSpinBox();
    // C5-8: TableView clamps the row height to >= 27 and defaults to 27, so the dialog does too.
    boxTableRowHeight->setRange(27, 100);
    tableRowHeightLayout->addWidget(boxTableRowHeight);

    auto &settings = ApplicationWindow::getSettings();
    settings.beginGroup("[Table]");
    boxTableRowHeight->setValue(settings.value("DefaultRowHeight", 27).toInt());
    settings.endGroup();

    QVBoxLayout *tablesPageLayout = new QVBoxLayout(tables);
    tablesPageLayout->addWidget(boxTableComments);
    tablesPageLayout->addLayout(tableRowHeightLayout, 1);
    tablesPageLayout->addLayout(topLayout, 1);
    tablesPageLayout->addWidget(groupBoxTableCol);
    tablesPageLayout->addWidget(groupBoxTableFonts);
    tablesPageLayout->addStretch();
}

QLabel *ConfigDialog::addPresetNote()
{
    auto *note = new QLabel();
    note->setObjectName(QStringLiteral("ConfigNewGraphPresetNote"));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color:#555;"));
    d_presetNotes << note;
    return note;
}

void ConfigDialog::updatePresetNotes()
{
    const bool preset = !boxNewGraphStylePreset->currentData().toString().isEmpty();
    for (QLabel *note : d_presetNotes)
        note->setVisible(preset);
}

void ConfigDialog::initPlotsPage()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();

    plotsTabWidget = new QTabWidget();
    plotOptions = new QWidget();

    QVBoxLayout *optionsTabLayout = new QVBoxLayout(plotOptions);
    optionsTabLayout->setSpacing(5);

    QGroupBox *groupBoxOptions = new QGroupBox();
    optionsTabLayout->addWidget(groupBoxOptions);

    QGridLayout *optionsLayout = new QGridLayout(groupBoxOptions);

    boxAutoscaling = new QCheckBox();
    boxAutoscaling->setChecked(app->autoscale2DPlots);
    optionsLayout->addWidget(boxAutoscaling, 0, 0);

    boxScaleFonts = new QCheckBox();
    boxScaleFonts->setChecked(app->autoScaleFonts);
    optionsLayout->addWidget(boxScaleFonts, 0, 1);

    boxTitle = new QCheckBox();
    boxTitle->setChecked(app->titleOn);
    optionsLayout->addWidget(boxTitle, 1, 0);

    boxAllAxes = new QCheckBox();
    boxAllAxes->setChecked(app->allAxesOn);
    optionsLayout->addWidget(boxAllAxes, 1, 1);

    boxAntialiasing = new QCheckBox();
    boxAntialiasing->setChecked(app->antialiasing2DPlots);
    optionsLayout->addWidget(boxAntialiasing, 2, 0);

    boxBackbones = new QCheckBox();
    boxBackbones->setChecked(app->drawBackbones);
    optionsLayout->addWidget(boxBackbones, 2, 1);

    boxFrame = new QCheckBox();
    boxFrame->setChecked(app->canvasFrameOn);
    optionsLayout->addWidget(boxFrame, 3, 0);

    boxDataInFront = new QCheckBox();
    boxDataInFront->setObjectName(QStringLiteral("boxDataInFront"));
    boxDataInFront->setChecked(app->dataInFront2DPlots);
    optionsLayout->addWidget(boxDataInFront, 3, 1);

    labelFrameWidth = new QLabel();
    optionsLayout->addWidget(labelFrameWidth, 4, 0);
    boxFrameWidth = new QSpinBox();
    optionsLayout->addWidget(boxFrameWidth, 4, 1);
    boxFrameWidth->setRange(1, 100);
    boxFrameWidth->setValue(app->canvasFrameWidth);
    if (!app->canvasFrameOn) {
        labelFrameWidth->hide();
        boxFrameWidth->hide();
    }

    lblAxesLineWidth = new QLabel();
    optionsLayout->addWidget(lblAxesLineWidth, 5, 0);
    boxLineWidth = new QSpinBox();
    boxLineWidth->setObjectName(QStringLiteral("ConfigDefaultFrameLineWidth"));
    const int minFrameLw = int(std::ceil(PlotStyleLimits::kAxisLineWidthMin));
    const int maxFrameLw = qMax(int(PlotStyleLimits::kAxisLineWidthMax), app->axesLineWidth);
    boxLineWidth->setRange(minFrameLw, maxFrameLw);
    boxLineWidth->setSuffix(QStringLiteral(" px"));
    boxLineWidth->setValue(qMax(minFrameLw, app->axesLineWidth));
    lblAxesLineWidth->setBuddy(boxLineWidth);
    optionsLayout->addWidget(boxLineWidth, 5, 1);

    boxApplyFrameWidthToOpenGraphs = new QCheckBox();
    boxApplyFrameWidthToOpenGraphs->setObjectName(
            QStringLiteral("ConfigApplyFrameWidthToOpenGraphs"));
    boxApplyFrameWidthToOpenGraphs->setChecked(false);
    optionsLayout->addWidget(boxApplyFrameWidthToOpenGraphs, 6, 0, 1, 2);

    lblMargin = new QLabel();
    optionsLayout->addWidget(lblMargin, 7, 0);
    boxMargin = new QSpinBox();
    boxMargin->setRange(0, 1000);
    boxMargin->setSingleStep(5);
    boxMargin->setValue(app->defaultPlotMargin);
    optionsLayout->addWidget(boxMargin, 7, 1);

    lblNewGraphStylePreset = new QLabel();
    optionsLayout->addWidget(lblNewGraphStylePreset, 8, 0);
    boxNewGraphStylePreset = new QComboBox();
    boxNewGraphStylePreset->setObjectName(QStringLiteral("ConfigNewGraphStylePreset"));
    lblNewGraphStylePreset->setBuddy(boxNewGraphStylePreset);
    optionsLayout->addWidget(boxNewGraphStylePreset, 8, 1);

    optionsLayout->addWidget(addPresetNote(), 9, 0, 1, 2);
    connect(boxNewGraphStylePreset, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &ConfigDialog::updatePresetNotes);

    optionsLayout->setRowStretch(10, 1);

    boxResize = new QCheckBox();
    boxResize->setChecked(!app->autoResizeLayers);
    if (boxResize->isChecked())
        boxScaleFonts->setEnabled(false);

    optionsTabLayout->addWidget(boxResize);

    plotsTabWidget->addTab(plotOptions, QString());

    initCurvesPage();

    plotsTabWidget->addTab(curves, QString());

    plotTicks = new QWidget();
    QVBoxLayout *plotTicksLayout = new QVBoxLayout(plotTicks);

    QGroupBox *ticksGroupBox = new QGroupBox();
    QGridLayout *ticksLayout = new QGridLayout(ticksGroupBox);
    plotTicksLayout->addWidget(ticksGroupBox);

    lblMajTicks = new QLabel();
    ticksLayout->addWidget(lblMajTicks, 0, 0);
    boxMajTicks = new QComboBox();
    ticksLayout->addWidget(boxMajTicks, 0, 1);

    lblMajTicksLength = new QLabel();
    ticksLayout->addWidget(lblMajTicksLength, 0, 2);
    boxMajTicksLength = new QSpinBox();
    boxMajTicksLength->setRange(0, 100);
    boxMajTicksLength->setValue(app->majTicksLength);
    ticksLayout->addWidget(boxMajTicksLength, 0, 3);

    lblMinTicks = new QLabel();
    ticksLayout->addWidget(lblMinTicks, 1, 0);
    boxMinTicks = new QComboBox();
    ticksLayout->addWidget(boxMinTicks, 1, 1);

    lblMinTicksLength = new QLabel();
    ticksLayout->addWidget(lblMinTicksLength, 1, 2);
    boxMinTicksLength = new QSpinBox();
    boxMinTicksLength->setRange(0, 100);
    boxMinTicksLength->setValue(app->minTicksLength);
    ticksLayout->addWidget(boxMinTicksLength, 1, 3);

    // 目盛り線の太さ (主・副共通)。0 は「枠線と同じ」で、Options タブの軸線 (枠線) の太さに追従する
    lblTicksLineWidth = new QLabel();
    ticksLayout->addWidget(lblTicksLineWidth, 2, 0);
    boxTicksLineWidth = new QSpinBox();
    boxTicksLineWidth->setObjectName(QStringLiteral("ConfigDefaultTickLineWidth"));
    boxTicksLineWidth->setRange(
            0, qMax(int(PlotStyleLimits::kAxisLineWidthMax), app->ticksLineWidth));
    boxTicksLineWidth->setSuffix(QStringLiteral(" px"));
    boxTicksLineWidth->setValue(qMax(0, app->ticksLineWidth));
    lblTicksLineWidth->setBuddy(boxTicksLineWidth);
    ticksLayout->addWidget(boxTicksLineWidth, 2, 1);

    ticksLayout->addWidget(addPresetNote(), 3, 0, 1, 4);

    ticksLayout->setRowStretch(4, 1);

    plotsTabWidget->addTab(plotTicks, QString());

    plotFonts = new QWidget();
    QVBoxLayout *plotFontsLayout = new QVBoxLayout(plotFonts);

    QGroupBox *groupBox2DFonts = new QGroupBox();
    plotFontsLayout->addWidget(groupBox2DFonts);
    QVBoxLayout *fontsLayout = new QVBoxLayout(groupBox2DFonts);
    buttonTitleFont = new QPushButton();
    fontsLayout->addWidget(buttonTitleFont);
    buttonLegendFont = new QPushButton();
    fontsLayout->addWidget(buttonLegendFont);
    buttonAxesFont = new QPushButton();
    fontsLayout->addWidget(buttonAxesFont);
    buttonNumbersFont = new QPushButton();
    fontsLayout->addWidget(buttonNumbersFont);
    buttonTitleFont->setObjectName(QStringLiteral("ConfigDefaultTitleFont"));
    buttonLegendFont->setObjectName(QStringLiteral("ConfigDefaultLegendFont"));
    buttonAxesFont->setObjectName(QStringLiteral("ConfigDefaultAxisTitleFont"));
    buttonNumbersFont->setObjectName(QStringLiteral("ConfigDefaultTickNumberFont"));
    fontsLayout->addWidget(addPresetNote());
    fontsLayout->addStretch();

    plotsTabWidget->addTab(plotFonts, QString());

    plotPrint = new QWidget();
    // C5-8: the two print options sit in a titled group box like the other tabs (they used to
    // float loose at the top of an otherwise empty page).
    QVBoxLayout *printPageLayout = new QVBoxLayout(plotPrint);
    groupBoxPrint = new QGroupBox();
    QVBoxLayout *printLayout = new QVBoxLayout(groupBoxPrint);
    printLayout->setSpacing(5);
    printPageLayout->addWidget(groupBoxPrint);
    printPageLayout->addStretch(1);

    boxScaleLayersOnPrint = new QCheckBox();
    boxScaleLayersOnPrint->setChecked(app->d_scale_plots_on_print);
    printLayout->addWidget(boxScaleLayersOnPrint);

    boxPrintCropmarks = new QCheckBox();
    boxPrintCropmarks->setChecked(app->d_print_cropmarks);
    printLayout->addWidget(boxPrintCropmarks);
    plotsTabWidget->addTab(plotPrint, QString());

    connect(boxResize, SIGNAL(clicked()), this, SLOT(enableScaleFonts()));
    connect(boxFrame, SIGNAL(toggled(bool)), this, SLOT(showFrameWidth(bool)));
    connect(buttonAxesFont, SIGNAL(clicked()), this, SLOT(pickAxesFont()));
    connect(buttonNumbersFont, SIGNAL(clicked()), this, SLOT(pickNumbersFont()));
    connect(buttonLegendFont, SIGNAL(clicked()), this, SLOT(pickLegendFont()));
    connect(buttonTitleFont, SIGNAL(clicked()), this, SLOT(pickTitleFont()));
}

void ConfigDialog::enableScaleFonts()
{
    if (boxResize->isChecked())
        boxScaleFonts->setEnabled(false);
    else
        boxScaleFonts->setEnabled(true);
}

void ConfigDialog::showFrameWidth(bool ok)
{
    if (!ok) {
        boxFrameWidth->hide();
        labelFrameWidth->hide();
    } else {
        boxFrameWidth->show();
        labelFrameWidth->show();
    }
}

void ConfigDialog::initPlots3DPage()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();
    plots3D = new QWidget();

    QGroupBox *topBox = new QGroupBox();
    QGridLayout *topLayout = new QGridLayout(topBox);
    topLayout->setSpacing(5);

    lblResolution = new QLabel();
    topLayout->addWidget(lblResolution, 0, 0);
    boxResolution = new QSpinBox();
    boxResolution->setRange(1, 100);
    boxResolution->setValue(app->plot3DResolution);
    topLayout->addWidget(boxResolution, 0, 1);

    boxShowLegend = new QCheckBox();
    boxShowLegend->setChecked(app->showPlot3DLegend);
    topLayout->addWidget(boxShowLegend, 1, 0);

    boxShowProjection = new QCheckBox();
    boxShowProjection->setChecked(app->showPlot3DProjection);
    topLayout->addWidget(boxShowProjection, 1, 1);

    boxSmoothMesh = new QCheckBox();
    boxSmoothMesh->setChecked(app->smooth3DMesh);
    topLayout->addWidget(boxSmoothMesh, 2, 0);

    boxOrthogonal = new QCheckBox();
    boxOrthogonal->setChecked(app->orthogonal3DPlots);
    topLayout->addWidget(boxOrthogonal, 2, 1);

    boxAutoscale3DPlots = new QCheckBox();
    boxAutoscale3DPlots->setChecked(app->autoscale3DPlots);
    topLayout->addWidget(boxAutoscale3DPlots, 3, 0);

    groupBox3DCol = new QGroupBox();
    QGridLayout *middleLayout = new QGridLayout(groupBox3DCol);

    btnFromColor = new QPushButton();
    middleLayout->addWidget(btnFromColor, 0, 0);
    btnLabels = new QPushButton();
    middleLayout->addWidget(btnLabels, 0, 1);
    btnMesh = new QPushButton();
    middleLayout->addWidget(btnMesh, 0, 2);
    btnGrid = new QPushButton();
    middleLayout->addWidget(btnGrid, 0, 3);
    btnToColor = new QPushButton();
    middleLayout->addWidget(btnToColor, 1, 0);
    btnNumbers = new QPushButton();
    middleLayout->addWidget(btnNumbers, 1, 1);
    btnAxes = new QPushButton();
    middleLayout->addWidget(btnAxes, 1, 2);
    btnBackground3D = new QPushButton();
    middleLayout->addWidget(btnBackground3D, 1, 3);

    groupBox3DFonts = new QGroupBox();
    QHBoxLayout *bottomLayout = new QHBoxLayout(groupBox3DFonts);

    btnTitleFnt = new QPushButton();
    bottomLayout->addWidget(btnTitleFnt);
    btnLabelsFnt = new QPushButton();
    bottomLayout->addWidget(btnLabelsFnt);
    btnNumFnt = new QPushButton();
    bottomLayout->addWidget(btnNumFnt);

    QVBoxLayout *plots3DPageLayout = new QVBoxLayout(plots3D);
    plots3DPageLayout->addWidget(topBox);
    plots3DPageLayout->addWidget(groupBox3DCol);
    plots3DPageLayout->addWidget(groupBox3DFonts);
    plots3DPageLayout->addStretch();

    connect(btnAxes, SIGNAL(clicked()), this, SLOT(pick3DAxesColor()));
    connect(btnLabels, SIGNAL(clicked()), this, SLOT(pick3DLabelsColor()));
    connect(btnNumbers, SIGNAL(clicked()), this, SLOT(pick3DNumbersColor()));
    connect(btnBackground3D, SIGNAL(clicked()), this, SLOT(pick3DBackgroundColor()));
    connect(btnFromColor, SIGNAL(clicked()), this, SLOT(pickDataMinColor()));
    connect(btnToColor, SIGNAL(clicked()), this, SLOT(pickDataMaxColor()));
    connect(btnGrid, SIGNAL(clicked()), this, SLOT(pickGridColor()));
    connect(btnMesh, SIGNAL(clicked()), this, SLOT(pickMeshColor()));

    connect(btnNumFnt, SIGNAL(clicked()), this, SLOT(pick3DNumbersFont()));
    connect(btnTitleFnt, SIGNAL(clicked()), this, SLOT(pick3DTitleFont()));
    connect(btnLabelsFnt, SIGNAL(clicked()), this, SLOT(pick3DAxesFont()));
}

void ConfigDialog::initAppPage()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();

    appTabWidget = new QTabWidget(generalDialog);

    application = new QWidget();
    QVBoxLayout *applicationLayout = new QVBoxLayout(application);
    QGroupBox *groupBoxApp = new QGroupBox();
    applicationLayout->addWidget(groupBoxApp);
    QGridLayout *topBoxLayout = new QGridLayout(groupBoxApp);

    lblLanguage = new QLabel();
    topBoxLayout->addWidget(lblLanguage, 0, 0);
    boxLanguage = new QComboBox();
    insertLanguagesList();
    topBoxLayout->addWidget(boxLanguage, 0, 1);

    lblUiStyle = new QLabel();
    topBoxLayout->addWidget(lblUiStyle, 1, 0);
    boxUiStyle = new QComboBox();
    boxUiStyle->setObjectName(QStringLiteral("ConfigUiStyleCombo"));
    boxUiStyle->setAccessibleName(tr("UI Style"));
    topBoxLayout->addWidget(boxUiStyle, 1, 1);

    // H6: the "Style" (Qt widget style) choice was removed. ToriGraph always uses its own
    // theme (ModernUiTheme), so the selection was saved but had no visible effect.

    // C5-3: the "Main Font" choice was removed. The application font is set by the QSS theme,
    // so the selection was saved but never took effect.

    lblScriptingLanguage = new QLabel();
    topBoxLayout->addWidget(lblScriptingLanguage, 3, 0);
    boxScriptingLanguage = new QComboBox();
    QStringList llist = ScriptingLangManager::languages();
    boxScriptingLanguage->addItems(llist);
    boxScriptingLanguage->setCurrentIndex(llist.indexOf(app->defaultScriptingLang));
    topBoxLayout->addWidget(boxScriptingLanguage, 3, 1);
    const bool showLegacyScripting = app && app->showsLegacyUi();
    lblScriptingLanguage->setVisible(showLegacyScripting);
    boxScriptingLanguage->setVisible(showLegacyScripting);

    boxSave = new QCheckBox();
    boxSave->setChecked(app->autoSave);
    topBoxLayout->addWidget(boxSave, 4, 0);

    boxMinutes = new QSpinBox();
    boxMinutes->setRange(1, 100);
    boxMinutes->setValue(app->autoSaveTime);
    boxMinutes->setEnabled(app->autoSave);
    topBoxLayout->addWidget(boxMinutes, 4, 1);

    lblUndoLimit = new QLabel();
    topBoxLayout->addWidget(lblUndoLimit, 5, 0);
    boxUndoLimit = new QSpinBox();
    boxUndoLimit->setRange(1, 10000);
    boxUndoLimit->setValue(app->undoLimit > 0 ? app->undoLimit : 50);
    topBoxLayout->addWidget(boxUndoLimit, 5, 1);

    topBoxLayout->setRowStretch(6, 1);

    groupBoxUpdates = new QGroupBox();
    groupBoxUpdates->setObjectName(QStringLiteral("ConfigUpdatesGroup"));
    groupBoxUpdates->setAccessibleName(tr("Software Updates"));
    QVBoxLayout *updatesLayout = new QVBoxLayout(groupBoxUpdates);
    updatesLayout->setSpacing(6);

    boxSearchUpdates = new QCheckBox();
    boxSearchUpdates->setObjectName(QStringLiteral("ConfigAutoCheckUpdatesCheck"));
    boxSearchUpdates->setAccessibleName(tr("Automatically check for updates on startup"));
#ifdef SEARCH_FOR_UPDATES
    boxSearchUpdates->setChecked(app->autoSearchUpdates);
#else
    boxSearchUpdates->setChecked(
            ApplicationWindow::getSettings().value("/General/AutoSearchUpdates", false).toBool());
#endif
    updatesLayout->addWidget(boxSearchUpdates);

    boxUpdatePreRelease = new QCheckBox();
    boxUpdatePreRelease->setObjectName(QStringLiteral("ConfigUpdatePreReleaseCheck"));
    boxUpdatePreRelease->setAccessibleName(tr("Include pre-release / beta versions"));
    boxUpdatePreRelease->setChecked(ApplicationWindow::getSettings()
                                            .value("AutoUpdate/IncludePreReleases", false)
                                            .toBool());
    updatesLayout->addWidget(boxUpdatePreRelease);

    QHBoxLayout *updateBtnRow = new QHBoxLayout();
    btnCheckUpdatesNow = new QPushButton();
    btnCheckUpdatesNow->setObjectName(QStringLiteral("ConfigCheckUpdatesNowBtn"));
    btnCheckUpdatesNow->setAccessibleName(tr("Check for Updates Now..."));
    btnCheckUpdatesNow->setIcon(IconLoader::duotoneIcon(QStringLiteral("update-check"), 20));
    updateBtnRow->addWidget(btnCheckUpdatesNow);
    updateBtnRow->addStretch(1);
    updatesLayout->addLayout(updateBtnRow);

    applicationLayout->addWidget(groupBoxUpdates);
    // GUI improvement items 10 and 12: shortcut list and the local usage record
    d_userAssistGroup = new UserAssistConfigGroup(app, application);
    applicationLayout->addWidget(d_userAssistGroup);
    applicationLayout->addStretch(1);

    connect(btnCheckUpdatesNow, SIGNAL(clicked()), this, SLOT(checkForUpdatesFromDialog()));

    appTabWidget->addTab(application, QString());

    initConfirmationsPage();

    appTabWidget->addTab(confirm, QString());

    // C5-3: the "Colors" tab (workspace / panels / panels text) was removed. The QSS theme
    // paints those surfaces, so the saved colors never showed up.

    numericFormatPage = new QWidget();
    QVBoxLayout *numLayout = new QVBoxLayout(numericFormatPage);
    QGroupBox *numericFormatBox = new QGroupBox();
    numLayout->addWidget(numericFormatBox);
    QGridLayout *numericFormatLayout = new QGridLayout(numericFormatBox);

    lblAppPrecision = new QLabel();
    numericFormatLayout->addWidget(lblAppPrecision, 0, 0);
    boxAppPrecision = new QSpinBox();
    boxAppPrecision->setRange(0, 16);
    boxAppPrecision->setValue(app->d_decimal_digits);
    numericFormatLayout->addWidget(boxAppPrecision, 0, 1);

    lblDecimalSeparator = new QLabel();
    numericFormatLayout->addWidget(lblDecimalSeparator, 1, 0);
    boxDecimalSeparator = new QComboBox();

    numericFormatLayout->addWidget(boxDecimalSeparator, 1, 1);

    boxUseGroupSeparator = new QCheckBox();
    boxUseGroupSeparator->setChecked(!(QLocale().numberOptions() & QLocale::OmitGroupSeparator));

    numericFormatLayout->addWidget(boxUseGroupSeparator, 2, 0);

    boxSeparatorPreview = new QLabel();
    boxSeparatorPreview->setFrameStyle(QFrame::Panel | QFrame::Sunken);
    numericFormatLayout->addWidget(boxSeparatorPreview, 2, 1);

    lblDefaultNumericFormat = new QLabel();
    boxDefaultNumericFormat = new QComboBox();

    numericFormatLayout->addWidget(lblDefaultNumericFormat, 3, 0);
    numericFormatLayout->addWidget(boxDefaultNumericFormat, 3, 1);

    auto &settings = ApplicationWindow::getSettings();
    lblForeignSeparator = new QLabel();
    numericFormatLayout->addWidget(lblForeignSeparator, 4, 0);
    boxUseForeignSeparator = new QCheckBox();
    boxUseForeignSeparator->setChecked(settings.value("/General/UseForeignSeparator").toBool());
    numericFormatLayout->addWidget(boxUseForeignSeparator, 4, 1);

    lblConvertToTextColumn = new QLabel();
    numericFormatLayout->addWidget(lblConvertToTextColumn, 5, 0);

    boxConvertToTextColumn = new QCheckBox();
    boxConvertToTextColumn->setChecked(
            settings.value("/General/SetColumnTypeToTextOnInvalidInput", true).toBool());
    numericFormatLayout->addWidget(boxConvertToTextColumn, 5, 1);

    // C5-8: the stretch row sits below the last content row (it used to be row 4, which held
    // the "foreign separator" option and so stretched that row instead of the empty space).
    numericFormatLayout->setRowStretch(6, 1);

    appTabWidget->addTab(numericFormatPage, QString());

    connect(boxLanguage, SIGNAL(activated(int)), this, SLOT(switchToLanguage(int)));
    connect(boxSave, SIGNAL(toggled(bool)), boxMinutes, SLOT(setEnabled(bool)));
    connect(boxUseGroupSeparator, SIGNAL(toggled(bool)), this, SLOT(updateDecSepPreview()));
    connect(boxDecimalSeparator, SIGNAL(currentIndexChanged(int)), this,
            SLOT(updateDecSepPreview()));
    connect(boxAppPrecision, SIGNAL(valueChanged(int)), this, SLOT(updateDecSepPreview()));
}

void ConfigDialog::initFittingPage()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();
    fitPage = new QWidget();

    groupBoxFittingCurve = new QGroupBox();
    QGridLayout *fittingCurveLayout = new QGridLayout(groupBoxFittingCurve);
    fittingCurveLayout->setSpacing(5);

    generatePointsBtn = new QRadioButton();
    generatePointsBtn->setChecked(app->generateUniformFitPoints);
    fittingCurveLayout->addWidget(generatePointsBtn, 0, 0);

    lblPoints = new QLabel();
    fittingCurveLayout->addWidget(lblPoints, 0, 1);
    generatePointsBox = new QSpinBox();
    generatePointsBox->setRange(0, 1000000);
    generatePointsBox->setSingleStep(10);
    generatePointsBox->setValue(app->fitPoints);
    fittingCurveLayout->addWidget(generatePointsBox, 0, 2);

    linearFit2PointsBox = new QCheckBox();
    linearFit2PointsBox->setChecked(app->d_2_linear_fit_points);
    fittingCurveLayout->addWidget(linearFit2PointsBox, 0, 3);

    showPointsBox(!app->generateUniformFitPoints);

    samePointsBtn = new QRadioButton();
    samePointsBtn->setChecked(!app->generateUniformFitPoints);
    fittingCurveLayout->addWidget(samePointsBtn, 1, 0);

    groupBoxMultiPeak = new QGroupBox();
    groupBoxMultiPeak->setCheckable(true);
    groupBoxMultiPeak->setChecked(app->generatePeakCurves);

    QHBoxLayout *multiPeakLayout = new QHBoxLayout(groupBoxMultiPeak);

    lblPeaksColor = new QLabel();
    multiPeakLayout->addWidget(lblPeaksColor);
    boxPeaksColor = new ColorButton();
    boxPeaksColor->setColor(app->peakCurvesColor);
    multiPeakLayout->addWidget(boxPeaksColor);

    groupBoxFitParameters = new QGroupBox();
    QGridLayout *fitParamsLayout = new QGridLayout(groupBoxFitParameters);

    lblPrecision = new QLabel();
    fitParamsLayout->addWidget(lblPrecision, 0, 0);
    boxPrecision = new QSpinBox();
    boxPrecision->setRange(1, 15);
    fitParamsLayout->addWidget(boxPrecision, 0, 1);
    boxPrecision->setValue(qBound(1, app->fit_output_precision, 15));

    logBox = new QCheckBox();
    logBox->setChecked(app->writeFitResultsToLog);
    fitParamsLayout->addWidget(logBox, 1, 0);

    plotLabelBox = new QCheckBox();
    plotLabelBox->setChecked(app->pasteFitResultsToPlot);
    fitParamsLayout->addWidget(plotLabelBox, 2, 0);

    scaleErrorsBox = new QCheckBox();
    fitParamsLayout->addWidget(scaleErrorsBox, 3, 0);
    scaleErrorsBox->setChecked(app->fit_scale_errors);

    QVBoxLayout *fitPageLayout = new QVBoxLayout(fitPage);
    fitPageLayout->addWidget(groupBoxFittingCurve);
    fitPageLayout->addWidget(groupBoxMultiPeak);
    fitPageLayout->addWidget(groupBoxFitParameters);
    fitPageLayout->addStretch();

    connect(samePointsBtn, SIGNAL(toggled(bool)), this, SLOT(showPointsBox(bool)));
    connect(generatePointsBtn, SIGNAL(toggled(bool)), this, SLOT(showPointsBox(bool)));
}

void ConfigDialog::initCurvesPage()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();

    curves = new QWidget();

    QGroupBox *curvesGroupBox = new QGroupBox();
    QGridLayout *curvesBoxLayout = new QGridLayout(curvesGroupBox);

    lblCurveStyle = new QLabel();
    curvesBoxLayout->addWidget(lblCurveStyle, 0, 0);
    boxCurveStyle = new QComboBox();
    curvesBoxLayout->addWidget(boxCurveStyle, 0, 1);

    lblLineWidth = new QLabel();
    curvesBoxLayout->addWidget(lblLineWidth, 1, 0);
    boxCurveLineWidth = new QSpinBox();
    boxCurveLineWidth->setRange(1, 100);
    boxCurveLineWidth->setValue(app->defaultCurveLineWidth);
    curvesBoxLayout->addWidget(boxCurveLineWidth, 1, 1);

    lblSymbSize = new QLabel();
    curvesBoxLayout->addWidget(lblSymbSize, 2, 0);
    boxSymbolSize = new QSpinBox();
    boxSymbolSize->setRange(1, 100);
    boxSymbolSize->setValue(app->defaultSymbolSize / 2);
    curvesBoxLayout->addWidget(boxSymbolSize, 2, 1);

    lblDefaultCurvePalette = new QLabel();
    curvesBoxLayout->addWidget(lblDefaultCurvePalette, 3, 0);
    boxDefaultCurvePalette = new QComboBox();
    boxDefaultCurvePalette->setObjectName(QStringLiteral("ConfigDefaultCurvePalette"));
    lblDefaultCurvePalette->setBuddy(boxDefaultCurvePalette);
    curvesBoxLayout->addWidget(boxDefaultCurvePalette, 3, 1);

    curvesBoxLayout->addWidget(addPresetNote(), 4, 0, 1, 2);

    curvesBoxLayout->setRowStretch(5, 1);

    QHBoxLayout *curvesPageLayout = new QHBoxLayout(curves);
    curvesPageLayout->addWidget(curvesGroupBox);
}

void ConfigDialog::initConfirmationsPage()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();
    confirm = new QWidget();

    groupBoxConfirm = new QGroupBox();
    QVBoxLayout *layout = new QVBoxLayout(groupBoxConfirm);

    boxFolders = new QCheckBox();
    boxFolders->setChecked(app->confirmCloseFolder);
    layout->addWidget(boxFolders);

    boxTables = new QCheckBox();
    boxTables->setChecked(app->confirmCloseTable);
    layout->addWidget(boxTables);

    boxMatrices = new QCheckBox();
    boxMatrices->setChecked(app->confirmCloseMatrix);
    layout->addWidget(boxMatrices);

    boxPlots2D = new QCheckBox();
    boxPlots2D->setChecked(app->confirmClosePlot2D);
    layout->addWidget(boxPlots2D);

    boxPlots3D = new QCheckBox();
    boxPlots3D->setChecked(app->confirmClosePlot3D);
    layout->addWidget(boxPlots3D);

    boxNotes = new QCheckBox();
    boxNotes->setChecked(app->confirmCloseNotes);
    layout->addWidget(boxNotes);

    layout->addStretch();

    QHBoxLayout *confirmPageLayout = new QHBoxLayout(confirm);
    confirmPageLayout->addWidget(groupBoxConfirm);
}

void ConfigDialog::languageChange()
{
    setWindowTitle(tr("Preferences"));
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();

    // pages list. A5-1: the list is rebuilt on every language switch; remember the selected
    // row (and keep the signals quiet while rebuilding, so the stacked page does not flicker to
    // "none" and the selection does not fall back to row 0).
    const int prevRow = itemsList->currentRow();
    {
        const QSignalBlocker blockList(itemsList);
        itemsList->clear();
        itemsList->addItem(tr("General"));
        itemsList->addItem(tr("Tables"));
        itemsList->addItem(tr("2D Plots"));
        itemsList->addItem(tr("3D Plots"));
        itemsList->addItem(tr("Fitting"));
        itemsList->setCurrentRow((prevRow >= 0 && prevRow < itemsList->count()) ? prevRow : 0);
    }
    // C5-8: the 3D Plots page belongs to the "other-field / advanced features" set.
    const bool showAdvancedDomain = app && app->showsAdvancedDomainFeatures();
    itemsList->item(3)->setHidden(!showAdvancedDomain);
    if (itemsList->currentRow() == 3 && !showAdvancedDomain)
        itemsList->setCurrentRow(0);
    setCurrentPage(itemsList->currentRow());
    auto pageIcon = [](const QString &semanticId) -> QIcon {
        return IconLoader::duotoneIcon(semanticId, 32);
    };
    itemsList->item(0)->setIcon(pageIcon(QStringLiteral("settings")));
    itemsList->item(1)->setIcon(pageIcon(QStringLiteral("new-table")));
    itemsList->item(2)->setIcon(pageIcon(QStringLiteral("plot-line-symbol")));
    itemsList->item(3)->setIcon(pageIcon(QStringLiteral("plot-3d-surface")));
    itemsList->item(4)->setIcon(pageIcon(QStringLiteral("fit-nonlinear")));
    itemsList->setIconSize(QSize(32, 32));
    // calculate a sensible width for the items list
    // (default QListWidget size is 256 which looks too big)
    QFontMetrics fm(itemsList->font());
    int width = 32, i;
    for (i = 0; i < itemsList->count(); i++) {
#if QT_VERSION < QT_VERSION_CHECK(5, 11, 0)
        auto newWidth = fm.width(itemsList->item(i)->text());
#else
        auto newWidth = fm.horizontalAdvance(itemsList->item(i)->text());
#endif
        if (newWidth > width)
            width = newWidth;
    }
    const int navWidth = qMax(148, itemsList->iconSize().width() + width + 56);
    itemsList->setMinimumWidth(navWidth);
    itemsList->setMaximumWidth(navWidth + 20);
    itemsList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // resize the list to the calculated width
    itemsList->resize(navWidth, itemsList->height());

    // plots 2D page
    plotsTabWidget->setTabText(plotsTabWidget->indexOf(plotOptions), tr("Options"));
    plotsTabWidget->setTabText(plotsTabWidget->indexOf(curves), tr("Curves"));
    plotsTabWidget->setTabText(plotsTabWidget->indexOf(plotTicks), tr("Ticks"));
    plotsTabWidget->setTabText(plotsTabWidget->indexOf(plotFonts), tr("Fonts"));

    boxResize->setText(tr("Do not &resize layers when window size changes"));

    lblMinTicksLength->setText(tr("Length"));

    lblAxesLineWidth->setText(tr("Axes linewidth"));
    lblMajTicksLength->setText(tr("Length"));
    lblMajTicks->setText(tr("Major Ticks"));
    lblMinTicks->setText(tr("Minor Ticks"));
    lblTicksLineWidth->setText(tr("Tick line width"));
    boxTicksLineWidth->setAccessibleName(tr("Tick line width"));
    boxTicksLineWidth->setSpecialValueText(tr("Same as frame line"));
    boxTicksLineWidth->setToolTip(tr("Line width of the major and minor ticks of new layers. "
                                     "0 draws them as thick as the axes (frame) line"));
    boxLineWidth->setAccessibleName(tr("Axes linewidth"));
    boxLineWidth->setToolTip(
            tr("Default line width of the 4-edge graph frame (axis backbone) for new 2D graphs."));
    if (boxApplyFrameWidthToOpenGraphs) {
        boxApplyFrameWidthToOpenGraphs->setText(
                tr("Apply frame and tick line widths to open graphs"));
        boxApplyFrameWidthToOpenGraphs->setAccessibleName(
                tr("Apply frame and tick line widths to open graphs"));
        boxApplyFrameWidthToOpenGraphs->setToolTip(
                tr("When checked, OK or Apply also updates the frame and tick line widths of "
                   "currently open 2D graphs."));
    }

    lblMargin->setText(tr("Margin"));
    if (lblNewGraphStylePreset && boxNewGraphStylePreset) {
        lblNewGraphStylePreset->setText(tr("Preset applied to new graphs"));
        boxNewGraphStylePreset->setAccessibleName(tr("Preset applied to new graphs"));
        const QString curPreset = (boxNewGraphStylePreset->count() > 0)
                ? boxNewGraphStylePreset->currentData().toString()
                : MultiLayer::newGraphStylePresetId();
        const QSignalBlocker blockPreset(boxNewGraphStylePreset);
        boxNewGraphStylePreset->clear();
        boxNewGraphStylePreset->addItem(QObject::tr("None (keep plain pixel page)"), QString());
        const QVector<MultiLayer::GraphStylePresetSpec> presets = MultiLayer::listStylePresets();
        for (const auto &p : presets) {
            const QString disp =
                    p.builtIn ? QObject::tr(p.name.toUtf8().constData()) : p.name;
            boxNewGraphStylePreset->addItem(disp, p.id);
        }
        int pIdx = boxNewGraphStylePreset->findData(curPreset);
        if (pIdx < 0 && !curPreset.isEmpty()) {
            boxNewGraphStylePreset->addItem(curPreset, curPreset);
            pIdx = boxNewGraphStylePreset->count() - 1;
        }
        boxNewGraphStylePreset->setCurrentIndex(pIdx >= 0 ? pIdx : 0);
        // in the order in which the tabs are made: Options, Curves, Ticks, Fonts
        const QString replaced = tr("The preset for new graphs (Options tab) replaces these "
                                    "values. Choose None there to use them.");
        const QString notes[] = {
            tr("In new graphs the preset replaces the axes line width, backbones and canvas frame, "
               "and the values of the tabs Curves, Ticks and Fonts. Choose None to use your own "
               "values."),
            tr("The preset for new graphs (Options tab) replaces the line width and the symbol "
               "size. Choose None there to use these values."),
            replaced, replaced
        };
        for (int i = 0; i < d_presetNotes.size(); ++i)
            d_presetNotes[i]->setText(notes[i]);
        updatePresetNotes();
    }
    labelFrameWidth->setText(tr("Frame width"));
    boxBackbones->setText(tr("Axes &backbones"));
    boxFrame->setText(tr("Canvas Fra&me"));
    boxAllAxes->setText(tr("Sho&w all axes"));
    boxTitle->setText(tr("Show &Title"));
    boxScaleFonts->setText(tr("Scale &Fonts"));
    boxAutoscaling->setText(tr("Auto&scaling"));
    boxAntialiasing->setText(tr("Antia&liasing"));
    boxDataInFront->setText(tr("Draw data points in front of a&xes"));
    boxDataInFront->setToolTip(
            tr("New layers draw symbols lying on the frame or axis lines on top of them, "
               "without cutting them off"));

    boxMajTicks->clear();
    boxMajTicks->addItem(tr("None"));
    boxMajTicks->addItem(tr("Out"));
    boxMajTicks->addItem(tr("In & Out"));
    boxMajTicks->addItem(tr("In"));

    boxMinTicks->clear();
    boxMinTicks->addItem(tr("None"));
    boxMinTicks->addItem(tr("Out"));
    boxMinTicks->addItem(tr("In & Out"));
    boxMinTicks->addItem(tr("In"));

    boxMajTicks->setCurrentIndex(app->majTicksStyle);
    boxMinTicks->setCurrentIndex(app->minTicksStyle);

    plotsTabWidget->setTabText(plotsTabWidget->indexOf(plotPrint), tr("Print"));
    groupBoxPrint->setTitle(tr("Printing"));
    boxPrintCropmarks->setText(tr("Print Crop &Marks"));
    boxScaleLayersOnPrint->setText(tr("&Scale layers to paper size"));

    // confirmations page
    groupBoxConfirm->setTitle(tr("Prompt on closing"));
    boxFolders->setText(tr("Folders"));
    boxTables->setText(tr("Tables"));
    boxPlots3D->setText(tr("3D Plots"));
    boxPlots2D->setText(tr("2D Plots"));
    boxMatrices->setText(tr("Matrices"));
    boxNotes->setText(tr("&Notes"));
    boxPlots3D->setVisible(showAdvancedDomain); // 3D plots are an advanced-feature item (C5-8)

    buttonOk->setText(tr("&OK"));
    buttonCancel->setText(tr("&Cancel"));
    buttonApply->setText(tr("&Apply"));
    buttonTextFont->setText(tr("&Text Font"));
    buttonHeaderFont->setText(tr("&Labels Font"));
    updatePlotFontButtons();

    // application page
    appTabWidget->setTabText(appTabWidget->indexOf(application), tr("Application"));
    appTabWidget->setTabText(appTabWidget->indexOf(confirm), tr("Confirmations"));
    appTabWidget->setTabText(appTabWidget->indexOf(numericFormatPage), tr("Numeric Format"));

    lblLanguage->setText(tr("Language"));
    if (lblUiStyle)
        lblUiStyle->setText(tr("UI Style"));
    if (boxUiStyle) {
        const QSignalBlocker blockUi(boxUiStyle);
        boxUiStyle->clear();
        boxUiStyle->addItem(tr("GUI 1.0.0"), QStringLiteral("origin"));
        boxUiStyle->addItem(tr("ToriGraph UI (Ribbon)"), QStringLiteral("torigraph"));
        const QString curStyle = app ? app->uiStyleName() : QStringLiteral("origin");
        const int idx = boxUiStyle->findData(curStyle);
        boxUiStyle->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    lblUndoLimit->setText(tr("Undo/Redo History limit"));
    boxUndoLimit->setToolTip(tr("A project or graph that already has steps to undo keeps its old "
                                "limit until it is opened again."));
    // D5-8: this timer writes a recovery copy (ApplicationWindow::timerEvent ->
    // writeRecoveryFile); it never overwrites the open project file, so "Save every" misled.
    boxSave->setText(tr("Create a recovery copy every"));
    const QString recoveryHelp =
            tr("The project file you are working on is not overwritten. A recovery copy is written "
               "to the application data folder at this interval and offered for restoring the next "
               "time ToriGraph starts after an unexpected exit.");
    boxSave->setToolTip(recoveryHelp);
    boxMinutes->setToolTip(recoveryHelp);
    if (groupBoxUpdates) {
        groupBoxUpdates->setTitle(tr("Software Updates"));
        groupBoxUpdates->setAccessibleName(tr("Software Updates"));
    }
    if (boxSearchUpdates) {
        boxSearchUpdates->setText(tr("Automatically check for updates on startup"));
        boxSearchUpdates->setAccessibleName(tr("Automatically check for updates on startup"));
    }
    if (boxUpdatePreRelease) {
        boxUpdatePreRelease->setText(tr("Include pre-release / beta versions"));
        boxUpdatePreRelease->setAccessibleName(tr("Include pre-release / beta versions"));
    }
    if (btnCheckUpdatesNow) {
        btnCheckUpdatesNow->setText(tr("Check for Updates Now..."));
        btnCheckUpdatesNow->setAccessibleName(tr("Check for Updates Now..."));
    }
    boxMinutes->setSuffix(tr(" minutes"));
    lblScriptingLanguage->setText(tr("Default scripting language"));
    if (app) {
        const bool showLegacyScripting = app->showsLegacyUi();
        lblScriptingLanguage->setVisible(showLegacyScripting);
        boxScriptingLanguage->setVisible(showLegacyScripting);
    }

    lblDefaultNumericFormat->setText(tr("Default numeric format"));
    lblForeignSeparator->setText(
            tr("Consider ',' and '.' interchangeable on input in numerical columns"));
    lblConvertToTextColumn->setText(
            tr("Convert numerical columns to text columns when pasting non-numeric values"));
    boxDefaultNumericFormat->clear();
    boxDefaultNumericFormat->addItem(tr("Decimal"), QVariant('f'));
    boxDefaultNumericFormat->addItem(tr("Scientific (e)"), QVariant('e'));
    boxDefaultNumericFormat->addItem(tr("Scientific (E)"), QVariant('E'));
    boxDefaultNumericFormat->addItem(tr("Automatic (e)"), QVariant('g'));
    boxDefaultNumericFormat->addItem(tr("Automatic (E)"), QVariant('G'));
    int format_index = boxDefaultNumericFormat->findData(app->d_default_numeric_format);
    boxDefaultNumericFormat->setCurrentIndex(format_index);

    boxUseGroupSeparator->setText(
            tr("Use group separator", "option: use separator every 3 digits"));
    lblAppPrecision->setText(tr("Default Number of Decimal Digits"));
    lblDecimalSeparator->setText(tr("Decimal Separators"));
    boxDecimalSeparator->clear();
    boxDecimalSeparator->addItem(tr("default") + " (" + QLocale::system().toString(1000.0, 'f', 1)
                                 + ")");
    boxDecimalSeparator->addItem(QLocale::c().toString(1000.0, 'f', 1));
    boxDecimalSeparator->addItem(QLocale(QLocale::German).toString(1000.0, 'f', 1));
    boxDecimalSeparator->addItem(QLocale(QLocale::French).toString(1000.0, 'f', 1));

    if (QLocale().name() == QLocale::c().name())
        boxDecimalSeparator->setCurrentIndex(1);
    else if (QLocale().name() == QLocale(QLocale::German).name())
        boxDecimalSeparator->setCurrentIndex(2);
    else if (QLocale().name() == QLocale(QLocale::French).name())
        boxDecimalSeparator->setCurrentIndex(3);

    boxSeparatorPreview->setText(
            tr("Preview:", "preview of the decimal separator") + " "
            + QLocale().toString(1000.1234567890123456, 'f', boxAppPrecision->value()));

    // tables page
    boxTableComments->setText(tr("&Display Comments in Header"));
    lblTableRowHeight->setText(tr("Default Row Height"));
    groupBoxTableCol->setTitle(tr("Colors"));
    lblSeparator->setText(tr("Default Column Separator"));
    boxSeparator->clear();
    boxSeparator->addItem(tr("TAB"));
    boxSeparator->addItem(tr("SPACE"));
    boxSeparator->addItem(";" + tr("TAB"));
    boxSeparator->addItem("," + tr("TAB"));
    boxSeparator->addItem(";" + tr("SPACE"));
    boxSeparator->addItem("," + tr("SPACE"));
    boxSeparator->addItem(";");
    boxSeparator->addItem(",");
    setColumnSeparator(app->columnSeparator);

    lblTableBackground->setText(tr("Background"));
    lblTextColor->setText(tr("Text"));
    lblHeaderColor->setText(tr("Labels"));
    groupBoxTableFonts->setTitle(tr("Fonts"));

    // curves page
    lblCurveStyle->setText(tr("Default curve style"));
    lblLineWidth->setText(tr("Line width"));
    lblSymbSize->setText(tr("Symbol size"));
    if (lblDefaultCurvePalette && boxDefaultCurvePalette) {
        Graph::registerPaletteTranslations();
        lblDefaultCurvePalette->setText(tr("Colors for new curves:"));
        boxDefaultCurvePalette->setAccessibleName(tr("Colors for new curves:"));
        const QString curPal = (boxDefaultCurvePalette->count() > 0)
                ? boxDefaultCurvePalette->currentData().toString()
                : Graph::defaultCurvePaletteName();
        const QSignalBlocker blockPal(boxDefaultCurvePalette);
        boxDefaultCurvePalette->clear();
        boxDefaultCurvePalette->addItem(
                QObject::tr("ToriGraph Standard (black, vermilion, blue, ...)"),
                Graph::toriGraphStandardPaletteName());
        boxDefaultCurvePalette->addItem(QObject::tr("Origin Classic (black, red, blue, ...)"),
                                        Graph::originClassicPaletteName());
        boxDefaultCurvePalette->addItem(QObject::tr("Okabe-Ito (Colorblind Safe)"),
                                        Graph::okabeItoPaletteName());
        boxDefaultCurvePalette->addItem(QObject::tr("Matplotlib (tab10)"),
                                        Graph::tab10PaletteName());
        int palIdx = boxDefaultCurvePalette->findData(curPal);
        if (palIdx < 0 && !curPal.isEmpty()) {
            boxDefaultCurvePalette->addItem(QObject::tr(curPal.toUtf8().constData()), curPal);
            palIdx = boxDefaultCurvePalette->count() - 1;
        }
        boxDefaultCurvePalette->setCurrentIndex(palIdx >= 0 ? palIdx : 0);
    }

    boxCurveStyle->clear();
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-line")), tr("Line"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-scatter")), tr("Scatter"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-line-symbol")),
                           tr("Line + Symbol"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-bars")),
                           tr("Vertical drop lines"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-spline")), tr("Spline"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-line")),
                           tr("Vertical steps"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-line")),
                           tr("Horizontal steps"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-area")), tr("Area"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-bars")),
                           tr("Vertical Bars"));
    boxCurveStyle->addItem(pageIcon(QStringLiteral("plot-hbar")),
                           tr("Horizontal Bars"));

    int style = app->defaultCurveStyle;
    if (style == Graph::Line)
        boxCurveStyle->setCurrentIndex(0);
    else if (style == Graph::Scatter)
        boxCurveStyle->setCurrentIndex(1);
    else if (style == Graph::LineSymbols)
        boxCurveStyle->setCurrentIndex(2);
    else if (style == Graph::VerticalDropLines)
        boxCurveStyle->setCurrentIndex(3);
    else if (style == Graph::Spline)
        boxCurveStyle->setCurrentIndex(4);
    else if (style == Graph::VerticalSteps)
        boxCurveStyle->setCurrentIndex(5);
    else if (style == Graph::HorizontalSteps)
        boxCurveStyle->setCurrentIndex(6);
    else if (style == Graph::Area)
        boxCurveStyle->setCurrentIndex(7);
    else if (style == Graph::VerticalBars)
        boxCurveStyle->setCurrentIndex(8);
    else if (style == Graph::HorizontalBars)
        boxCurveStyle->setCurrentIndex(9);

    // plots 3D
    lblResolution->setText(tr("Resolution"));
    boxResolution->setSpecialValueText("1 " + tr("(all data shown)"));
    boxShowLegend->setText(tr("&Show Legend"));
    boxShowProjection->setText(tr("Show &Projection"));
    btnFromColor->setText(tr("&Data Max"));
    boxSmoothMesh->setText(tr("Smoot&h Line"));
    boxOrthogonal->setText(tr("O&rthogonal"));
    btnLabels->setText(tr("Lab&els"));
    btnMesh->setText(tr("Mesh &Line"));
    btnGrid->setText(tr("&Grid"));
    btnToColor->setText(tr("Data &Min"));
    btnNumbers->setText(tr("&Numbers"));
    btnAxes->setText(tr("A&xes"));
    btnBackground3D->setText(tr("&Background"));
    groupBox3DCol->setTitle(tr("Colors"));
    groupBox3DFonts->setTitle(tr("Fonts"));
    btnTitleFnt->setText(tr("&Title"));
    btnLabelsFnt->setText(tr("&Axes Labels"));
    btnNumFnt->setText(tr("&Numbers"));
    boxAutoscale3DPlots->setText(tr("Autosca&ling"));

    // Fitting page
    groupBoxFittingCurve->setTitle(tr("Generated Fit Curve"));
    generatePointsBtn->setText(tr("Uniform X Function"));
    lblPoints->setText(tr("Points"));
    samePointsBtn->setText(tr("Same X as Fitting Data"));
    linearFit2PointsBox->setText(tr("2 points for linear fits"));

    groupBoxMultiPeak->setTitle(tr("Display Peak Curves for Multi-peak Fits"));

    groupBoxFitParameters->setTitle(tr("Parameters Output"));
    lblPrecision->setText(tr("Significant Digits"));
    logBox->setText(tr("Write Parameters to Result Log"));
    plotLabelBox->setText(tr("Paste Parameters to Plot"));
    scaleErrorsBox->setText(tr("Scale Errors with sqrt(Chi^2/doF)"));
    groupBoxMultiPeak->setTitle(tr("Display Peak Curves for Multi-peak Fits"));
    lblPeaksColor->setText(tr("Peaks Color"));
}

void ConfigDialog::accept()
{
    if (applySettings())
        QDialog::accept();
}

void ConfigDialog::done(int r)
{
    QDialog::done(r);
    if (testAttribute(Qt::WA_DeleteOnClose))
        deleteLater();
}

void ConfigDialog::apply()
{
    applySettings();
}

bool ConfigDialog::applySettings()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();
    if (!app)
        return false;

    // Validate before mutating any state or persisting settings.
    QString sep = boxSeparator->currentText();
    sep.replace(tr("TAB"), "\t", Qt::CaseInsensitive);
    sep.replace("\\t", "\t");
    sep.replace(tr("SPACE"), " ");
    sep.replace("\\s", " ");

    if (sep.contains(QRegExp("[0-9.eE+-]")) != 0) {
        if (itemsList)
            itemsList->setCurrentRow(1);
        generalDialog->setCurrentWidget(tables);
        QPointer<ConfigDialog> self(this);
        SafeModal::warning(
                this, tr("Import options error"),
                tr("The separator must not contain the following characters: 0-9eE.+-"));
        if (self && boxSeparator)
            boxSeparator->setFocus();
        return false;
    }

    app->columnSeparator = sep;
    app->customizeTables(buttonBackground->color(), buttonText->color(), buttonHeader->color(),
                         textFont, headerFont, boxTableComments->isChecked());
    // Only a changed style replaces the one remembered with the page of the last graph.
    const QFont axesFontBefore = app->plotAxesFont, numbersFontBefore = app->plotNumbersFont;
    const bool plotStyleChanged = app->axesLineWidth != boxLineWidth->value()
            || app->majTicksLength != boxMajTicksLength->value()
            || app->minTicksLength != boxMinTicksLength->value()
            || app->ticksLineWidth != boxTicksLineWidth->value()
            || app->majTicksStyle != boxMajTicks->currentIndex()
            || app->minTicksStyle != boxMinTicks->currentIndex()
            || app->plotAxesFont != axesFont || app->plotNumbersFont != numbersFont
            || app->plotLegendFont != legendFont;
    // 2D plots page: options tab
    app->titleOn = boxTitle->isChecked();
    app->allAxesOn = boxAllAxes->isChecked();
    app->canvasFrameOn = boxFrame->isChecked();
    app->canvasFrameWidth = boxFrameWidth->value();
    app->drawBackbones = boxBackbones->isChecked();
    app->axesLineWidth = boxLineWidth->value();
    app->defaultPlotMargin = boxMargin->value();
    if (boxNewGraphStylePreset)
        MultiLayer::setNewGraphStylePresetId(boxNewGraphStylePreset->currentData().toString());
    app->dataInFront2DPlots = boxDataInFront->isChecked();
    app->setGraphDefaultSettings(boxAutoscaling->isChecked(), boxScaleFonts->isChecked(),
                                 boxResize->isChecked(), boxAntialiasing->isChecked());
    // 2D plots page: curves tab
    app->defaultCurveStyle = curveStyle();
    app->defaultCurveLineWidth = boxCurveLineWidth->value();
    app->defaultSymbolSize = 2 * boxSymbolSize->value() + 1;
    if (boxDefaultCurvePalette) {
        Graph::setDefaultCurvePaletteName(boxDefaultCurvePalette->currentData().toString());
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->syncSeriesSchemeToDefaultPalette();
    }
    // 2D plots page: ticks tab
    app->majTicksLength = boxMajTicksLength->value();
    app->minTicksLength = boxMinTicksLength->value();
    app->ticksLineWidth = boxTicksLineWidth->value(); // 0 = 枠線と同じ
    app->majTicksStyle = boxMajTicks->currentIndex();
    app->minTicksStyle = boxMinTicks->currentIndex();
    // 2D plots page: fonts tab
    app->plotAxesFont = axesFont;
    app->plotNumbersFont = numbersFont;
    app->plotLegendFont = legendFont;
    app->plotTitleFont = titleFont;
    // 2D plots page: print tab
    app->d_print_cropmarks = boxPrintCropmarks->isChecked();
    app->d_scale_plots_on_print = boxScaleLayersOnPrint->isChecked();
    QList<MyWidget *> windows = app->windowsList();
    foreach (MyWidget *w, windows) {
        if (w->inherits("MultiLayer")) {
            ((MultiLayer *)w)->setScaleLayersOnPrint(boxScaleLayersOnPrint->isChecked());
            ((MultiLayer *)w)->printCropmarks(boxPrintCropmarks->isChecked());
        }
    }
    if (boxApplyFrameWidthToOpenGraphs && boxApplyFrameWidthToOpenGraphs->isChecked()) {
        for (MyWidget *w : windows) {
            MultiLayer *ml = qobject_cast<MultiLayer *>(w);
            if (!ml)
                continue;
            bool updatedLayer = false;
            const QList<Graph *> layers = ml->layersList();
            for (Graph *g : layers) {
                if (!g || g->isPiePlot() || g->isTernaryPlot() || g->isPolarPlot())
                    continue;
                g->setAxesLinewidth(app->axesLineWidth);
                g->setTicksLinewidth(app->ticksLineWidth);
                g->replot();
                updatedLayer = true;
            }
            if (updatedLayer)
                ml->notifyChanges();
        }
    }
    // general page: application tab (Main Font removed, C5-3)
    if (boxSearchUpdates) {
#ifdef SEARCH_FOR_UPDATES
        app->autoSearchUpdates = boxSearchUpdates->isChecked();
#endif
        ApplicationWindow::getSettings().setValue("/General/AutoSearchUpdates",
                                                  boxSearchUpdates->isChecked());
    }
    if (boxUpdatePreRelease) {
        ApplicationWindow::getSettings().setValue("AutoUpdate/IncludePreReleases",
                                                  boxUpdatePreRelease->isChecked());
    }
    app->setSaveSettings(boxSave->isChecked(), boxMinutes->value());
    app->defaultScriptingLang = boxScriptingLanguage->currentText();

    app->undoLimit = boxUndoLimit->value();
    if (app->project() && app->project()->undoStack())
        app->project()->undoStack()->setUndoLimit(app->undoLimit);

    if (boxUiStyle) {
        const QString chosenStyle = boxUiStyle->currentData().toString();
        if (!chosenStyle.isEmpty() && chosenStyle != app->uiStyleName())
            app->setUiStyleByName(chosenStyle, true);
    }

    // general page: numeric format tab
    app->d_decimal_digits = boxAppPrecision->value();
    QLocale locale;
    switch (boxDecimalSeparator->currentIndex()) {
    case 0:
        locale = QLocale::system();
        break;
    case 1:
        locale = QLocale::c();
        break;
    case 2:
        locale = QLocale(QLocale::German);
        break;
    case 3:
        locale = QLocale(QLocale::French);
        break;
    }

    int currentBoxIndex = boxDefaultNumericFormat->currentIndex();
    if (currentBoxIndex > -1) {
        app->d_default_numeric_format =
                boxDefaultNumericFormat->itemData(currentBoxIndex).toChar().toLatin1();
    }

    if (boxUseGroupSeparator->isChecked())
        locale.setNumberOptions(locale.numberOptions() & ~QLocale::OmitGroupSeparator);
    else
        locale.setNumberOptions(locale.numberOptions() | QLocale::OmitGroupSeparator);

    if (QLocale() != locale) {
        QLocale::setDefault(locale);
        app->localeChanged();
    }

    // general page: confirmations tab
    app->confirmCloseFolder = boxFolders->isChecked();
    app->updateConfirmOptions(boxTables->isChecked(), boxMatrices->isChecked(),
                              boxPlots2D->isChecked(), boxPlots3D->isChecked(),
                              boxNotes->isChecked());
    // general page: the colors tab was removed (C5-3), so app colors are left untouched.
    // 3D plots page
    app->plot3DColors = plot3DColors;
    app->showPlot3DLegend = boxShowLegend->isChecked();
    app->showPlot3DProjection = boxShowProjection->isChecked();
    app->plot3DResolution = boxResolution->value();
    app->plot3DTitleFont = plot3DTitleFont;
    app->plot3DNumbersFont = plot3DNumbersFont;
    app->plot3DAxesFont = plot3DAxesFont;
    // Open 3D graphs follow only the options changed here.
    const bool orthogonalChanged = app->orthogonal3DPlots != boxOrthogonal->isChecked();
    const bool smoothChanged = app->smooth3DMesh != boxSmoothMesh->isChecked();
    const bool autoscaleChanged = app->autoscale3DPlots != boxAutoscale3DPlots->isChecked();
    app->orthogonal3DPlots = boxOrthogonal->isChecked();
    app->smooth3DMesh = boxSmoothMesh->isChecked();
    app->autoscale3DPlots = boxAutoscale3DPlots->isChecked();
    app->setPlot3DOptions(smoothChanged, orthogonalChanged, autoscaleChanged);

    // fitting page
    app->fit_output_precision = boxPrecision->value();
    app->pasteFitResultsToPlot = plotLabelBox->isChecked();
    app->writeFitResultsToLog = logBox->isChecked();
    app->fitPoints = generatePointsBox->value();
    app->generateUniformFitPoints = generatePointsBtn->isChecked();
    app->generatePeakCurves = groupBoxMultiPeak->isChecked();
    app->peakCurvesColor = boxPeaksColor->color();
    app->fit_scale_errors = scaleErrorsBox->isChecked();
    app->d_2_linear_fit_points = linearFit2PointsBox->isChecked();
    if (plotStyleChanged)
        app->syncPlotDefaultsFromConfigDialog(axesFontBefore, numbersFontBefore);

    // Last, because languageChange() fills the lists anew and selects the values of the application.
    if (d_pendingLanguageIdx >= 0 && d_pendingLanguageIdx < app->locales.size()
        && app->locales.at(d_pendingLanguageIdx) != app->appLanguage) {
        app->switchToLanguage(d_pendingLanguageIdx);
        languageChange();
    }
    app->saveSettings();

    // calculate a sensible width for the items list
    // (default QListWidget size is 256 which looks too big)
    QFontMetrics fm(itemsList->font());
    int width = 32, i;
    for (i = 0; i < itemsList->count(); i++) {
#if QT_VERSION < QT_VERSION_CHECK(5, 11, 0)
        auto newWidth = fm.width(itemsList->item(i)->text());
#else
        auto newWidth = fm.horizontalAdvance(itemsList->item(i)->text());
#endif
        if (newWidth > width)
            width = newWidth;
    }
    const int navWidth = qMax(148, itemsList->iconSize().width() + width + 56);
    itemsList->setMinimumWidth(navWidth);
    itemsList->setMaximumWidth(navWidth + 20);
    itemsList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // resize the list to the calculated width
    itemsList->resize(navWidth, itemsList->height());

    auto &settings = ApplicationWindow::getSettings();
    settings.beginGroup("[Table]");
    settings.setValue("DefaultRowHeight", boxTableRowHeight->value());
    settings.endGroup();
    settings.setValue("/General/UseForeignSeparator", boxUseForeignSeparator->isChecked());
    settings.setValue("/General/SetColumnTypeToTextOnInvalidInput",
                      boxConvertToTextColumn->isChecked());
    if (d_userAssistGroup)
        d_userAssistGroup->apply();
    return true;
}

int ConfigDialog::curveStyle()
{
    int style = 0;
    switch (boxCurveStyle->currentIndex()) {
    case 0:
        style = Graph::Line;
        break;
    case 1:
        style = Graph::Scatter;
        break;
    case 2:
        style = Graph::LineSymbols;
        break;
    case 3:
        style = Graph::VerticalDropLines;
        break;
    case 4:
        style = Graph::Spline;
        break;
    case 5:
        style = Graph::VerticalSteps;
        break;
    case 6:
        style = Graph::HorizontalSteps;
        break;
    case 7:
        style = Graph::Area;
        break;
    case 8:
        style = Graph::VerticalBars;
        break;
    case 9:
        style = Graph::HorizontalBars;
        break;
    }
    return style;
}

void ConfigDialog::pickBgColor()
{
    QPointer<ConfigDialog> self(this);
    const QColor prev = buttonBackground->color();
    QColor c = SafeModal::getColor(prev, this);
    if (!self || !buttonBackground || !c.isValid() || c == prev)
        return;

    buttonBackground->setColor(c);
}

void ConfigDialog::pickTextColor()
{
    QPointer<ConfigDialog> self(this);
    const QColor prev = buttonText->color();
    QColor c = SafeModal::getColor(prev, this);
    if (!self || !buttonText || !c.isValid() || c == prev)
        return;

    buttonText->setColor(c);
}

void ConfigDialog::pickHeaderColor()
{
    QPointer<ConfigDialog> self(this);
    const QColor prev = buttonHeader->color();
    QColor c = SafeModal::getColor(prev, this);
    if (!self || !buttonHeader || !c.isValid() || c == prev)
        return;

    buttonHeader->setColor(c);
}

void ConfigDialog::pickTextFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, textFont, this);
    if (!self || !ok)
        return;
    textFont = PlotStyleLimits::preserveFractionalPtAfterFontDialog(textFont, font);
}

void ConfigDialog::pickHeaderFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, headerFont, this);
    if (!self || !ok)
        return;
    headerFont = PlotStyleLimits::preserveFractionalPtAfterFontDialog(headerFont, font);
}

void ConfigDialog::updatePlotFontButtons()
{
    auto caption = [](const QString &what, const QFont &f) {
        const double pt = PlotStyleLimits::effectiveFontPointSizeF(f, 12.0);
        QString style;
        if (f.bold())
            style += QStringLiteral(", ") + tr("Bold");
        if (f.italic())
            style += QStringLiteral(", ") + tr("Italic");
        return QStringLiteral("%1: %2 %3 pt%4")
                .arg(what, f.family(), QLocale().toString(pt, 'g', 4), style);
    };
    // The same words as the inspector and the plot dialog: axis titles, tick numbers,
    // legends and notes, graph title.
    buttonAxesFont->setText(caption(tr("A&xis titles"), axesFont));
    buttonNumbersFont->setText(caption(tr("Tick &numbers"), numbersFont));
    buttonLegendFont->setText(caption(tr("&Legends and notes"), legendFont));
    buttonTitleFont->setText(caption(tr("Graph t&itle"), titleFont));
    for (QPushButton *b : { buttonAxesFont, buttonNumbersFont, buttonLegendFont, buttonTitleFont })
        b->setToolTip(tr("Default font of new graphs. Click to change the typeface and size."));
}

void ConfigDialog::pickLegendFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, legendFont, this);
    if (!self || !ok)
        return;
    if (font.family().trimmed().isEmpty())
        font.setFamily(QStringLiteral("Arial"));
    legendFont = PlotStyleLimits::preserveFractionalPtAfterFontDialog(legendFont, font);
    updatePlotFontButtons();
}

void ConfigDialog::pickAxesFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, axesFont, this);
    if (!self || !ok)
        return;
    if (font.family().trimmed().isEmpty())
        font.setFamily(QStringLiteral("Arial"));
    axesFont = PlotStyleLimits::preserveFractionalPtAfterFontDialog(axesFont, font);
    updatePlotFontButtons();
}

void ConfigDialog::pickNumbersFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, numbersFont, this);
    if (!self || !ok)
        return;
    if (font.family().trimmed().isEmpty())
        font.setFamily(QStringLiteral("Arial"));
    numbersFont = PlotStyleLimits::preserveFractionalPtAfterFontDialog(numbersFont, font);
    updatePlotFontButtons();
}

void ConfigDialog::pickTitleFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, titleFont, this);
    if (!self || !ok)
        return;
    if (font.family().trimmed().isEmpty())
        font.setFamily(QStringLiteral("Arial"));
    titleFont = PlotStyleLimits::preserveFractionalPtAfterFontDialog(titleFont, font);
    updatePlotFontButtons();
}

void ConfigDialog::pickDataMaxColor()
{
    QPointer<ConfigDialog> self(this);
    QColor c = SafeModal::getColor(QColor(COLORVALUE(plot3DColors[0])), this);
    if (!self || !c.isValid())
        return;

    plot3DColors[0] = c.name();
}

void ConfigDialog::pickDataMinColor()
{
    QPointer<ConfigDialog> self(this);
    QColor c = SafeModal::getColor(QColor(COLORVALUE(plot3DColors[4])), this);
    if (!self || !c.isValid())
        return;

    plot3DColors[4] = c.name();
}

void ConfigDialog::pick3DBackgroundColor()
{
    QPointer<ConfigDialog> self(this);
    QColor c = SafeModal::getColor(QColor(COLORVALUE(plot3DColors[7])), this);
    if (!self || !c.isValid())
        return;

    plot3DColors[7] = c.name();
}

void ConfigDialog::pickMeshColor()
{
    QPointer<ConfigDialog> self(this);
    QColor c = SafeModal::getColor(QColor(COLORVALUE(plot3DColors[2])), this);
    if (!self || !c.isValid())
        return;

    plot3DColors[2] = c.name();
}

void ConfigDialog::pickGridColor()
{
    QPointer<ConfigDialog> self(this);
    QColor c = SafeModal::getColor(QColor(COLORVALUE(plot3DColors[3])), this);
    if (!self || !c.isValid())
        return;

    plot3DColors[3] = c.name();
}

void ConfigDialog::pick3DAxesColor()
{
    QPointer<ConfigDialog> self(this);
    QColor c = SafeModal::getColor(QColor(COLORVALUE(plot3DColors[6])), this);
    if (!self || !c.isValid())
        return;

    plot3DColors[6] = c.name();
}

void ConfigDialog::pick3DNumbersColor()
{
    QPointer<ConfigDialog> self(this);
    QColor c = SafeModal::getColor(QColor(COLORVALUE(plot3DColors[5])), this);
    if (!self || !c.isValid())
        return;

    plot3DColors[5] = c.name();
}

void ConfigDialog::pick3DLabelsColor()
{
    QPointer<ConfigDialog> self(this);
    QColor c = SafeModal::getColor(QColor(COLORVALUE(plot3DColors[1])), this);
    if (!self || !c.isValid())
        return;

    plot3DColors[1] = c.name();
}

void ConfigDialog::pick3DTitleFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, plot3DTitleFont, this);
    if (!self || !ok)
        return;
    plot3DTitleFont =
            PlotStyleLimits::preserveFractionalPtAfterFontDialog(plot3DTitleFont, font);
}

void ConfigDialog::pick3DNumbersFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, plot3DNumbersFont, this);
    if (!self || !ok)
        return;
    plot3DNumbersFont =
            PlotStyleLimits::preserveFractionalPtAfterFontDialog(plot3DNumbersFont, font);
}

void ConfigDialog::pick3DAxesFont()
{
    bool ok = false;
    QPointer<ConfigDialog> self(this);
    QFont font = SafeModal::getFont(&ok, plot3DAxesFont, this);
    if (!self || !ok)
        return;
    plot3DAxesFont = PlotStyleLimits::preserveFractionalPtAfterFontDialog(plot3DAxesFont, font);
}

void ConfigDialog::setColumnSeparator(const QString &sep)
{
    if (sep == "\t")
        boxSeparator->setCurrentIndex(0);
    else if (sep == " ")
        boxSeparator->setCurrentIndex(1);
    else if (sep == ";\t")
        boxSeparator->setCurrentIndex(2);
    else if (sep == ",\t")
        boxSeparator->setCurrentIndex(3);
    else if (sep == "; ")
        boxSeparator->setCurrentIndex(4);
    else if (sep == ", ")
        boxSeparator->setCurrentIndex(5);
    else if (sep == ";")
        boxSeparator->setCurrentIndex(6);
    else if (sep == ",")
        boxSeparator->setCurrentIndex(7);
    else {
        QString separator = sep;
        boxSeparator->setEditText(separator.replace(" ", "\\s").replace("\t", "\\t"));
    }
}

void ConfigDialog::switchToLanguage(int param)
{
    // Stage language selection until Apply/OK so Cancel leaves the application language intact.
    d_pendingLanguageIdx = param;
}

void ConfigDialog::insertLanguagesList()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();
    QDir dir(app->qmPath);
    QStringList locales = app->locales;
    QStringList languages;
    int lang = 0;
    for (int i = 0; i < (int)locales.size(); i++) {
        if (locales[i] == "en")
            languages.push_back(tr("English"));
        else if (locales[i] == "ja")
            languages.push_back(QString::fromUtf8("日本語 (Japanese)"));
        else {
            QTranslator translator;
            translator.load("scidavis_" + locales[i], app->qmPath);

            QString language =
                    translator.translate("ApplicationWindow", "English",
                                         "translate this to the language of the translation file, "
                                         "NOT to the meaning of English!");
            if (!language.isEmpty())
                languages.push_back(language);
            else
                languages.push_back(locales[i]);
        }

        if (locales[i] == app->appLanguage)
            lang = i;
    }
    boxLanguage->addItems(languages);
    boxLanguage->setCurrentIndex(lang);
    d_pendingLanguageIdx = lang;
}

void ConfigDialog::showPointsBox(bool)
{
    if (generatePointsBtn->isChecked()) {
        lblPoints->show();
        generatePointsBox->show();
        linearFit2PointsBox->show();
    } else {
        lblPoints->hide();
        generatePointsBox->hide();
        linearFit2PointsBox->hide();
    }
}

void ConfigDialog::updateDecSepPreview()
{
    QLocale locale;
    switch (boxDecimalSeparator->currentIndex()) {
    case 0:
        locale = QLocale::system();
        break;
    case 1:
        locale = QLocale::c();
        break;
    case 2:
        locale = QLocale(QLocale::German);
        break;
    case 3:
        locale = QLocale(QLocale::French);
        break;
    }

    if (boxUseGroupSeparator->isChecked())
        locale.setNumberOptions(locale.numberOptions() & ~QLocale::OmitGroupSeparator);
    else
        locale.setNumberOptions(locale.numberOptions() | QLocale::OmitGroupSeparator);

    boxSeparatorPreview->setText(
            tr("Preview:", "preview of the decimal separator") + " "
            + locale.toString(1000.1234567890123456, 'f', boxAppPrecision->value()));
}

void ConfigDialog::checkForUpdatesFromDialog()
{
    ApplicationWindow *app = (ApplicationWindow *)parentWidget();
    if (!app)
        return;

    // The check reads this setting at its start. Only OK and Apply store the check boxes.
    const QString preKey = QStringLiteral("AutoUpdate/IncludePreReleases");
    const QVariant storedPre = ApplicationWindow::getSettings().value(preKey);
    if (boxUpdatePreRelease)
        ApplicationWindow::getSettings().setValue(preKey, boxUpdatePreRelease->isChecked());

#ifdef SEARCH_FOR_UPDATES
    app->autoSearchUpdatesRequest = false;
    app->searchForUpdates();
#else
    if (!QMetaObject::invokeMethod(app, "searchForUpdates")) {
        AutoUpdater *updater = app->autoUpdater();
        if (!updater)
            updater = app->findChild<AutoUpdater *>();
        if (!updater)
            updater = new AutoUpdater(app, app);
        updater->checkForUpdates(false);
    }
#endif
    if (storedPre.isValid())
        ApplicationWindow::getSettings().setValue(preKey, storedPre);
    else
        ApplicationWindow::getSettings().remove(preKey);
}
