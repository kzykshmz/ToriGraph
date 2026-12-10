/***************************************************************************
    File                 : PlotDialog.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Custom curves dialog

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
#ifndef PLOTDIALOG_H
#define PLOTDIALOG_H

#include <QDialog>
#include <QPointer>
#include <QSet>
#include <QTreeWidgetItem>
#include "MultiLayer.h"

class QCheckBox;
class QComboBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QSplitter;
class QTabWidget;
class QTimer;
class QWidget;
class QStringList;
class QGroupBox;
class QDoubleSpinBox;
class QRadioButton;
class QTreeWidget;
class QUndoCommand;
class QUndoStack;

class LayerItem;
class CurveTreeItem;
class PatternBox;
class ColorButton;
class PenWidget;
class MultiLayer;
class SymbolBox;
class ColorMapEditor;
class QwtPlotItem;

//! Custom plot/curves dialog
class PlotDialog : public QDialog
{
    Q_OBJECT

public:
    PlotDialog(bool showExtended, QWidget *parent = 0, Qt::WindowFlags fl = Qt::Widget);
    void initFonts(const QFont &titlefont, const QFont &axesfont, const QFont &numbersfont,
                   const QFont &legendfont);
    void insertColumnsList(const QStringList &names) { columnNames = names; };
    void setMultiLayer(MultiLayer *ml);
    //! Reads the Fonts page from the graph (its active layer); setMultiLayer() calls it.
    void loadFontsFromGraph();
    //! Selects error bars in the tree and shows the Error Bars page. \a curveIndex is the index
    //! (in the current layer) of an error bar curve, or of a data curve with error bars (its
    //! first error bars are selected). Returns false if there are no such error bars.
    bool selectErrorBars(int curveIndex);
    //! Opens large enough for the tree item names and the tab pages (within the screen).
    void setVisible(bool visible) override;

public slots:
    void showAll(bool all);
    void togglePage(bool all) { showAll(all); }
    void selectCurve(int index);
    void reject() override;
    void done(int r) override;

private slots:
    //! Applies the pending edits of the current page (the dialog shows each edit at once).
    void applyLiveEdits();
    void showStatistics();
    void customVectorsPage(bool angleMag);
    void updateEndPointColumns(const QString &text);

    void fillBoxSymbols();
    void fillSymbols();
    bool acceptParams();
    void showWorksheet();
    void quit();

    int setPlotType(CurveTreeItem *item);
    void changePlotType(int plotType);
    void setActiveCurve(CurveTreeItem *item);

    void insertTabs(int plot_type);
    void updateTabWindow(QTreeWidgetItem *currentItem, QTreeWidgetItem *previousItem);
    void showAreaColor(bool show);

    void removeSelectedCurve();
    void moveSelectedCurveUp();
    void moveSelectedCurveDown();
    void onTreeItemChanged(QTreeWidgetItem *item, int column);
    void onHollowSymbolToggled(bool checked);

    /******* error bars options **************/
    void pickErrorBarsColor(QColor);
    void changeErrorBarsType();
    void changeErrorBarsPlus();
    void changeErrorBarsMinus();
    void changeErrorBarsThrough();

    void setAutomaticBinning();
    bool evaluateHistogramInputs(double *beginVal, double *endVal, double *binVal, bool showErrors);
    bool validInput();
    void showPlotAssociations(QTreeWidgetItem *item, int);

    void setPiePenStyle(const Qt::PenStyle &style);

    // box plots
    void setBoxType(int index);
    void setBoxRangeType(int index);
    void setWhiskersRange(int index);

    // spectrograms
    void showDefaultContourLinesBox(bool show);
    void onColorMapPresetChanged(int index);
    void onReversePaletteToggled(bool checked);
    void onCustomZRangeToggled(bool checked);

protected slots:
    void setActiveLayer(LayerItem *item);
    void updateTreeWidgetItem(QTreeWidgetItem *item);
    void updateBackgroundTransparency(int alpha);
    void updateCanvasTransparency(int alpha);
    void updateAntialiasing(bool on);
    void updateBorder(int width);
    void pickBackgroundColor(QColor);
    void pickCanvasColor(QColor);
    void pickBorderColor(QColor);
    void changeMargin(int);
    void setTitlesFont();
    void setAxesLabelsFont();
    void setAxesNumbersFont();
    void setLegendsFont();
    void editCurve();
    void openColorPaletteEditor();
    void openPageSetupFromDialog();
    void syncPageTabFromMultiLayer();

private:
    void closeEvent(QCloseEvent *e) override;
    void hideEvent(QHideEvent *e) override;

    // ---- external-edit synchronisation (right dock / canvas -> this dialog) -------------------
    void onMultiLayerModified();
    void syncFromMultiLayer();
    bool treeMatchesMultiLayer() const;
    void rebuildTreeFromMultiLayer();
    void populateTreeFromMultiLayer(bool selectActiveLayer);
    void reloadCurrentSelection();
    //! Commits pending (Apply-deferred) edits before an immediate structural operation.
    void flushPendingEdits();
    //! Plot type shown in the "Plot type" combo for \a item; \a tabType receives the plot type
    //! that decides which tab pages are inserted (see insertTabs()).
    int shownPlotType(const CurveTreeItem *item, int *tabType = nullptr) const;
    void rebuildCurveTabs(int plotType, bool keepCurrentTab);
    void syncFontSizeBoxes();

    void clearTabWidget();
    void initPageTab();
    void initAxesPage();
    void initLinePage();
    void initSymbolsPage();
    void initDropLinePage();
    void initGroupPage();
    void initLabelPage();
    void initHistogramPage();
    void initErrorsPage();
    void initSpacingPage();
    void initVectPage();
    void initBoxPage();
    void initPercentilePage();
    void initSpectrogramPage();
    void initLayerPage();
    void initFontsPage();
    void initPiePage();
    void initPrintPage();
    void contextMenuEvent(QContextMenuEvent *e);
    void connectTabDirtySignals(QWidget *tabPage);
    //! \a live: apply the edit shortly (text fields apply when editing finishes).
    void markTabDirty(QWidget *tabPage, bool live = true);
    //! Remembers the state Cancel returns to (on opening and on Apply).
    void takeBaseline();
    //! Cancel: puts the graph back as it was at the baseline (undoing this dialog's steps).
    void revertToBaseline();
    //! The graph's Undo stack moved without this dialog (an edit, Undo or Redo made in the
    //! inspector, on the canvas, in a menu ...): Cancel must keep it, so the baseline moves here.
    void onUndoIndexChanged();
    //! A wheel zoom on the canvas still waiting for its Undo step is pushed now, before this
    //! dialog starts its own edit, so it is not taken for one of this dialog's steps.
    void flushOutsideWheelUndo();
    //! The line, symbol edge / fill and error bar colours of a curve change together.
    void linkSeriesColor(const QColor &c, ColorButton *source);
    void applyFontRows(int sized, int faced);
    bool commitParamsForItem(QTreeWidgetItem *targetItem, bool explicitAccept);
    void moveSelectedCurveBy(int delta);
    void shiftCurveBy(int delta) { moveSelectedCurveBy(delta); }
    void updateCurveMoveButtons();

    QFont titleFont, legendFont, axesFont, numbersFont;
    enum FontRow { FontRowTitle = 1, FontRowAxisTitles = 2, FontRowNumbers = 4, FontRowLegend = 8 };
    //! Rows of the Fonts page whose pt box changed / whose font was chosen in the font dialog.
    int d_fontRowsSized = 0, d_fontRowsFaced = 0;

    QTimer *d_liveApplyTimer = nullptr;
    int d_baselineIndex = -1;
    const QUndoCommand *d_baselineTop = nullptr;
    QString d_baselineSnapshot;
    bool d_reverting = false;
    //! The Undo stack watched for steps made outside this dialog (that of d_ml).
    QPointer<QUndoStack> d_watchedUndoStack;
    QCheckBox *boxLinkLineColor = nullptr, *boxLinkSymbolColor = nullptr;
    bool d_linkingColors = false;
    //! Colour the error bars of the current curve take at the next commit (linked colours).
    QColor d_linkedErrorColor;
    QDoubleSpinBox *boxTitleFontSize = nullptr, *boxAxesLabelFontSize = nullptr,
                   *boxAxesNumberFontSize = nullptr, *boxLegendFontSize = nullptr;

    QPointer<MultiLayer> d_ml;
    bool d_loadingUi = false;
    //! > 0 while this dialog itself edits the MultiLayer (its modifiedPlot signal is ignored).
    int d_selfEditDepth = 0;
    struct SelfEditDepthGuard
    {
        QPointer<PlotDialog> dlg;
        explicit SelfEditDepthGuard(PlotDialog *d) : dlg(d)
        {
            if (dlg && dlg->d_selfEditDepth == 0 && !dlg->d_reverting)
                dlg->flushOutsideWheelUndo();
            if (dlg)
                ++dlg->d_selfEditDepth;
        }
        ~SelfEditDepthGuard()
        {
            if (dlg && dlg->d_selfEditDepth > 0)
                --dlg->d_selfEditDepth;
        }
        SelfEditDepthGuard(const SelfEditDepthGuard &) = delete;
        SelfEditDepthGuard &operator=(const SelfEditDepthGuard &) = delete;
    };
    //! Plot type whose tab pages are currently inserted for a curve (-1: not a curve page).
    int d_shownTabType = -1;
    //! An external edit arrived while Apply-deferred edits were pending; reload after they commit.
    bool d_externalSyncDeferred = false;
    QTimer *d_externalSyncTimer = nullptr;
    //! Exact 8-bit alpha of the layer background / canvas colour as loaded (the spin boxes show
    //! whole percent only, so an untouched value is written back unchanged).
    int d_bgAlphaLoaded = -1, d_canvasAlphaLoaded = -1;
    QSet<QWidget *> d_dirtyTabs;
    QWidget *d_leftTreePanel = nullptr;
    QSplitter *d_mainSplitter = nullptr;
    QPushButton *btnMoveCurveUp = nullptr;
    QPushButton *btnMoveCurveDown = nullptr;
    QCheckBox *boxHollowSymbol = nullptr;
    QStringList columnNames;

    QPushButton *btnTitle, *btnAxesLabels, *btnAxesNumbers, *btnLegend;
    ColorMapEditor *colorMapEditor;
    QWidget *curvePlotTypeBox, *layerPage, *piePage, *fontsPage, *printPage;
    QTreeWidget *listBox;
    QCheckBox *boxAntialiasing, *boxAll, *boxScaleLayers, *boxPrintCrops;
    QCheckBox *boxDataInFront;
    ColorButton *boxBorderColor, *boxBackgroundColor, *boxCanvasColor;
    QSpinBox *boxBackgroundTransparency, *boxCanvasTransparency, *boxBorderWidth, *boxMargin;
    QSpinBox *boxRadius, *boxPieLineWidth;
    ColorButton *boxFirstColor, *boxPieLineColor;
    PatternBox *boxPiePattern;
    QComboBox *boxPieLineStyle;

    QPushButton *buttonApply, *btnWorksheet;
    QPushButton *buttonOk, *btnMore;
    QPushButton *buttonCancel;
    QComboBox *boxPlotType;
    void updateGroupColorSwatches();
    void refreshGroupPageFromGraph(Graph *g, QwtPlotItem *item);
    void applyGroupSettingsToGraph(Graph *g, QwtPlotItem *activePlotItem);

    QWidget *linePage;
    QComboBox *boxConnect;
    PenWidget *penWidget;
    QDoubleSpinBox *boxPenWidth;
    QSpinBox *boxLineOpacity, *boxAreaOpacity, *boxSymbolOpacity;
    ColorButton *boxAreaColor;
    QCheckBox *boxLineColorAuto = nullptr;
    QWidget *symbolPage;
    QSpinBox *boxSymbolSize;
    ColorButton *boxSymbolColor, *boxFillColor;
    QCheckBox *boxSymbolColorAuto = nullptr;
    SymbolBox *boxSymbolStyle;
    PatternBox *boxPattern;
    QWidget *dropLinePage = nullptr;
    QCheckBox *boxDropLineVertical = nullptr;
    QCheckBox *boxDropLineHorizSteps = nullptr;
    QWidget *groupPage = nullptr;
    QRadioButton *radioGroupDependent = nullptr;
    QRadioButton *radioGroupIndependent = nullptr;
    QComboBox *comboGroupColorMode = nullptr;
    QComboBox *comboGroupPalette = nullptr;
    QListWidget *listGroupColorSwatches = nullptr;
    QPushButton *btnGroupEditPalette = nullptr;
    QComboBox *comboGroupPointCmapPreset = nullptr;
    QComboBox *comboGroupPointZCol = nullptr;
    QComboBox *comboGroupLineInc = nullptr;
    QComboBox *comboGroupSymbolInc = nullptr;
    QComboBox *comboGroupFillInc = nullptr;
    QWidget *labelPage = nullptr;
    QCheckBox *boxEnableDataLabels = nullptr;
    QComboBox *comboDataLabelFormat = nullptr;
    QComboBox *comboDataLabelColumn = nullptr;
    QFontComboBox *comboDataLabelFontFamily = nullptr;
    QCheckBox *boxDataLabelBold = nullptr;
    QCheckBox *boxDataLabelItalic = nullptr;
    QSpinBox *boxDataLabelSize = nullptr;
    ColorButton *boxDataLabelColor = nullptr;
    QComboBox *comboDataLabelPosition = nullptr;
    QSpinBox *boxDataLabelOffsetX = nullptr;
    QSpinBox *boxDataLabelOffsetY = nullptr;
    QTabWidget *privateTabWidget;
    QWidget *errorsPage, *spectrogramPage;
    QGroupBox *fillGroupBox;
    QCheckBox *plusBox;
    QCheckBox *minusBox;
    QCheckBox *xBox;
    ColorButton *colorBox, *levelsColorBox;
    ColorButton *vectColorBox;
    QDoubleSpinBox *widthBox; // error bar line width, kErrorBarWidthMin..Max px in 0.5 px steps
    QComboBox *capBox;
    QCheckBox *throughBox;
    QLabel *labelPosition, *labelXEnd, *labelYEnd;
    QGroupBox *GroupBoxH;
    QWidget *histogramPage, *spacingPage;
    QLineEdit *binSizeBox, *histogramBeginBox, *histogramEndBox;
    QCheckBox *automaticBox;
    QPushButton *buttonStatistics, *btnEditCurve, *btnColorPalette;
    QSpinBox *gapBox, *offsetBox, *boxWidth;
    QWidget *vectPage, *boxPage, *percentilePage, *axesPage;
    QComboBox *xEndBox, *yEndBox, *boxType, *boxWhiskersType, *boxWhiskersRange, *boxRange;
    QSpinBox *headAngleBox, *headLengthBox, *vectWidthBox, *boxPercSize;
    QDoubleSpinBox *boxEdgeWidth;
    QCheckBox *filledHeadBox;
    QSpinBox *boxCoef, *boxWhiskersCoef;
    QCheckBox *boxFillSymbols, *boxFillSymbol;
    QCheckBox *boxViolinMode, *boxShowDataPoints;
    ColorButton *boxPercFillColor, *boxEdgeColor;
    QLabel *whiskerCoeffLabel, *whiskerRangeLabel, *boxCoeffLabel;
    QLabel *boxRangeLabel, *whiskerCntLabel, *boxCntLabel;
    QGroupBox *GroupBoxVectEnd;
    QComboBox *vectPosBox, *boxXAxis, *boxYAxis, *colorScaleBox, *boxContourStyle;
    QSpinBox *levelsBox, *contourWidthBox, *colorScaleWidthBox;
    QGroupBox *levelsGroupBox, *axisScaleBox, *imageGroupBox;
    QGroupBox *defaultPenBox;
    QRadioButton *defaultContourBox, *autoContourBox;
    QComboBox *boxColorMapPreset;
    QCheckBox *boxReversePalette, *boxCustomZRange;
    QCheckBox *boxLogColorScale = nullptr, *boxCellBlocks = nullptr;
    QDoubleSpinBox *boxZMin, *boxZMax;
    QLineEdit *editColorBarTitle;

    SymbolBox *boxMaxStyle, *boxMinStyle, *boxMeanStyle, *box99Style, *box1Style;
    QDoubleSpinBox *whiskerCnt, *boxCnt;

    // OriginPro Page & Layer hierarchy controls
    // The Page tab only summarises the page; size / unit / DPI / background / zoom / fit are
    // edited in Page Setup (MultiLayer::showPageSetupDialog) so there is a single editor.
    QWidget *pageTab;
    QLabel *labelPageSize, *labelPageZoom;
    QPushButton *btnOpenPageSetup;

    // Position / size of the layer frame (the plot area the axes enclose), in page pixels.
    QSpinBox *boxLayerX, *boxLayerY, *boxLayerW, *boxLayerH;
    QCheckBox *boxKeepAspect;
    QDoubleSpinBox *boxAspectRatio;
    QRect d_layerFrameLoaded;
    double d_layerAspectLoaded = 0.0;
    bool d_layerKeepLoaded = false;
    bool d_linkingFrameSize = false;
    bool d_initialSizeFitted = false;
    void initLayerFrameControls();
    void fitInitialSizeToContents();
    void refreshFramePresetCombo();
    QComboBox *boxFramePreset;
    QComboBox *boxLinkParentLayer, *boxLinkXMode, *boxLinkYMode;
    QLineEdit *editLinkXFormula, *editLinkYFormula;
};

/*****************************************************************************
 *
 * Class LayerItem
 *
 *****************************************************************************/
//! LayerItem tree widget item class
class LayerItem : public QTreeWidgetItem
{
public:
    enum { LayerTreeItem = 1001 };
    LayerItem(Graph *g, QTreeWidgetItem *parent, const QString &s);

    Graph *graph() const { return d_graph.data(); };
    void setActive(bool select);
    void rebuildCurvesList();

protected:
    void insertCurvesList();
    QPointer<Graph> d_graph;
};

/*****************************************************************************
 *
 * Class CurveTreeItem
 *
 *****************************************************************************/
//! CurveTreeItem tree widget item class
class CurveTreeItem : public QTreeWidgetItem
{
public:
    enum { PlotCurveTreeItem = 1002 };
    CurveTreeItem(const QwtPlotItem *curve, LayerItem *parent, const QString &s);

    Graph *graph() const
    {
        const LayerItem *li = dynamic_cast<const LayerItem *>(parent());
        return li ? li->graph() : nullptr;
    };
    bool isCurveAlive() const;
    void setActive(bool on);

    const QwtPlotItem *plotItem() const;
    const QwtPlotItem *curve() const { return plotItem(); };
    void updatePlotItemPointer(const QwtPlotItem *curve) { d_curve = curve; }
    int plotItemType() const;
    int plotItemIndex() const;
    int plotItemStyle() const;

protected:
    const QwtPlotItem *d_curve;
};

#endif
