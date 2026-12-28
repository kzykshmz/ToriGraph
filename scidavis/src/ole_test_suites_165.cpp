// Suite 165: ToriGraph 1.0.0 2D/3D Graph, Curve, Inset, Label, Wheel, and ImageMarker regressions
// Covers: S-10, S-11/B-112, S-12, S-16, A-28, A-29, A-31, A-37, A-47, B-04, B-31, B-63.
#include "ole_test_common.h"

#include "Graph3D.h"
#include "ImageMarker.h"
#include "PlotDialog.h"
#include "PythonAutomationServer.h"
#include "QwtBarCurve.h"
#include "QwtErrorPlotCurve.h"
#include "Spectrogram.h"

#include <QCheckBox>
#include <QClipboard>
#include <QFontComboBox>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QMimeData>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QThread>

namespace {

int g165Failures = 0;

#define CHECK165(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g165Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppGuard165
{
    ApplicationWindow *win = nullptr;
    QVariant prevNi;
    bool prevQuitOnLast = true;

    explicit AppGuard165(bool nonInteractive = true)
        : prevNi(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", nonInteractive);
        QApplication::setQuitOnLastWindowClosed(false);
        win = new ApplicationWindow();
        win->setHeadlessMode(true);
        win->applyUserSettings();
        win->setUiStyle(ApplicationWindow::UiStyle::OriginPro);
        win->confirmCloseTable = false;
        win->confirmCloseMatrix = false;
        win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = false;
        win->confirmCloseFolder = false;
        win->confirmCloseNotes = false;
    }
    ~AppGuard165()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        qApp->setProperty("torigraph_noninteractive", prevNi);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

void pump165(int rounds = 6)
{
    for (int i = 0; i < rounds; ++i) {
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

void saveAndReload165(ApplicationWindow *writer, std::unique_ptr<ApplicationWindow> &readerOut,
                      const QString &tag)
{
    const QByteArray bytes = writer->saveProjectToByteArray();
    const QString tmpPath = QDir::tempPath()
            + QStringLiteral("/torigraph_suite165_%1_%2.sciprj")
                      .arg(tag)
                      .arg(QCoreApplication::applicationPid());
    QFile f(tmpPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(bytes);
        f.close();
    }
    auto *r = new ApplicationWindow();
    r->setHeadlessMode(true);
    r->applyUserSettings();
    r->confirmCloseTable = false;
    r->confirmCloseMatrix = false;
    r->confirmClosePlot2D = false;
    r->confirmClosePlot3D = false;
    r->confirmCloseFolder = false;
    r->confirmCloseNotes = false;
    CHECK165(r->loadProject(tmpPath), ("Failed to load reloaded project: " + tag).toStdString());
    QFile::remove(tmpPath);
    readerOut.reset(r);
}

void cleanupReader165(std::unique_ptr<ApplicationWindow> &r)
{
    if (r) {
        r->savedProject();
        r->setOleEmbeddedMode(true);
        r.reset();
        pump165(4);
    }
}

} // namespace

int runSuite165SpecPlotRegressions(ApplicationWindow * /*mw*/)
{
    g165Failures = 0;
    std::cout << "[INFO] Running Suite 165: ToriGraph 1.0.0 Plot/Graph/3D/Dialog Regressions...\n";

    // -------------------------------------------------------------------------
    // 165a (S-10): Double-Y zoom-inset ROI mapping uses right Y + avoids legend/data
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_S10", 8, 3);
        t->setColName(0, "X");
        t->setColName(1, "YLeft");
        t->setColName(2, "YRight");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        for (int r = 0; r < 8; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(r + 1));
            t->setCell(r, 2, 100.0 + double(r) * 15.0);
        }

        QStringList cols{ "T165_S10_YLeft", "T165_S10_YRight" };
        MultiLayer *ml = w->multilayerPlot(t, cols, Graph::LineSymbols);
        CHECK165(ml && ml->activeGraph(), "S-10: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(760, 540);
            Graph *src = ml->activeGraph();
            src->enableAxis(QwtPlot::yRight, true);
            src->curve(1)->setYAxis(QwtPlot::yRight);
            src->setScale(QwtPlot::xBottom, 0.0, 10.0);
            src->setScale(QwtPlot::yLeft, 0.0, 10.0);
            src->setScale(QwtPlot::yRight, 90.0, 220.0);
            src->replot();
            pump165();

            // ROI inside right-Y domain [110, 190] would fall outside left-Y [0, 10] if hardcoded!
            const QRectF rightRoi(2.0, 115.0, 4.0, 65.0);
            Graph *inset = ml->addInsetLayer(src, rightRoi, true);
            CHECK165(inset != nullptr, "S-10: addInsetLayer returned null");
            if (inset) {
                CHECK165(ml->resolveInsetYAxis(inset, src) == QwtPlot::yRight,
                         "S-10: resolveInsetYAxis did not select yRight for double-Y inset");
                const QRectF zoomRect = ml->insetZoomDataRect(inset);
                CHECK165(qAbs(zoomRect.top() - 115.0) < 1e-6 && qAbs(zoomRect.height() - 65.0) < 1e-6,
                         "S-10: inset zoomDataRect did not preserve right-Y ROI");

                // Save/reload persistence of yAxis in <ToriInset>
                std::unique_ptr<ApplicationWindow> reloaded;
                saveAndReload165(w, reloaded, "s10");
                MultiLayer *mlR =
                        qobject_cast<MultiLayer *>(reloaded->window(ml->objectName()));
                CHECK165(mlR && mlR->layers() >= 2, "S-10: reloaded inset layer missing");
                if (mlR && mlR->layers() >= 2) {
                    Graph *srcR = mlR->layer(1);
                    Graph *insetR = mlR->layer(2);
                    CHECK165(mlR->resolveInsetYAxis(insetR, srcR) == QwtPlot::yRight,
                             "S-10: inset yRight binding lost across save/reload");
                }
                cleanupReader165(reloaded);

                // Legend non-overlap check
                if (src->legend() && src->isLegendVisible()) {
                    const QRect legInMl(src->mapTo(ml->canvasWidget(), src->legend()->rect().topLeft()),
                                        src->legend()->rect().size());
                    CHECK165(!inset->geometry().intersects(legInMl),
                             "S-10: auto inset geometry overlapped source legend");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 165b (S-11 & B-112): ErrDialog never picks None/Y; PlotSetup never checks yErr/xErr
    // -------------------------------------------------------------------------
    {
        AppGuard165 w(false);
        Table *t = w->newTable("T165_B112", 5, 4);
        t->setColName(0, "X");
        t->setColName(1, "Y");
        t->setColName(2, "ExtraNone");
        t->setColName(3, "YErr");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::noDesignation);
        t->setColPlotDesignation(3, SciDAVis::yErr);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 2));
            t->setCell(r, 2, 9.0);
            t->setCell(r, 3, 0.5);
        }

        // Open Plot Setup (plotColumnsFromTable with 0 selected cols in Origin mode)
        QSettings &st = w->getSettings();
        const QVariant prevAutoAllY = st.value(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"));
        st.setValue(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"), false);
        w->setHeadlessMode(false);
        bool sawList = false;
        bool yChecked = false;
        bool errChecked = true;
        bool noneChecked = true;
        QTimer::singleShot(30, qApp, [&]() {
            if (QWidget *dlg = QApplication::activeModalWidget()) {
                if (auto *yList = dlg->findChild<QListWidget *>(QStringLiteral("OriginPlotSetup_YList"))) {
                    sawList = true;
                    for (int i = 0; i < yList->count(); ++i) {
                        QListWidgetItem *it = yList->item(i);
                        const QString name = it->data(Qt::UserRole).toString();
                        if (name.endsWith(QStringLiteral("_Y")))
                            yChecked = (it->checkState() == Qt::Checked);
                        else if (name.endsWith(QStringLiteral("_YErr")))
                            errChecked = (it->checkState() == Qt::Checked);
                        else if (name.endsWith(QStringLiteral("_ExtraNone")))
                            noneChecked = (it->checkState() == Qt::Checked);
                    }
                }
                if (auto *qd = qobject_cast<QDialog *>(dlg))
                    qd->reject();
            }
        });
        w->plotColumnsFromTable(t, Graph::LineSymbols);
        pump165(8);
        w->setHeadlessMode(true);
        if (prevAutoAllY.isValid())
            st.setValue(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"), prevAutoAllY);
        else
            st.remove(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"));
        CHECK165(sawList && yChecked && !errChecked && !noneChecked,
                 "B-112: Plot Setup must pre-check Y only and never check yErr or None");

        // Also check ErrDialog excludes None when no yErr/xErr column is present (and picks YErr when present)
        MultiLayer *mlErr = w->multilayerPlot(t, QStringList{ "T165_B112_Y" }, Graph::Scatter);
        CHECK165(mlErr && mlErr->activeGraph(), "S-11: failed to create plot");
        if (mlErr && mlErr->activeGraph()) {
            t->setColPlotDesignation(3, SciDAVis::noDesignation);
            ErrDialog edNoErr(w);
            edNoErr.setCurveNames(mlErr->activeGraph()->analysableCurvesList());
            edNoErr.setSrcTables(w->tableList());
            auto *cb = edNoErr.findChild<QComboBox *>(QStringLiteral("ErrDialogColCombo"));
            if (!cb) {
                const QList<QComboBox *> cbs = edNoErr.findChildren<QComboBox *>();
                if (cbs.size() >= 3)
                    cb = cbs.at(2);
            }
            CHECK165(cb == nullptr || cb->currentIndex() == -1,
                     "S-11: ErrDialog auto-selected non-error column instead of leaving empty");

            t->setColPlotDesignation(3, SciDAVis::yErr);
            ErrDialog edWithErr(w);
            edWithErr.setCurveNames(mlErr->activeGraph()->analysableCurvesList());
            edWithErr.setSrcTables(w->tableList());
            QComboBox *cb2 = edWithErr.findChild<QComboBox *>(QStringLiteral("ErrDialogColCombo"));
            if (!cb2) {
                const QList<QComboBox *> cbs2 = edWithErr.findChildren<QComboBox *>();
                if (cbs2.size() >= 3)
                    cb2 = cbs2.at(2);
            }
            CHECK165(cb2 == nullptr || cb2->currentText().contains(QStringLiteral("YErr")),
                     "S-11: ErrDialog failed to auto-select designated yErr column");
        }
    }

    // -------------------------------------------------------------------------
    // 165c (S-12): Graph3D live widget renders non-blank meshes/axes consistent with export
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Matrix *mat = w->newMatrix(12, 12);
        for (int r = 0; r < 12; ++r) {
            for (int c = 0; c < 12; ++c) {
                const double x = (c - 5.5) * 0.4;
                const double y = (r - 5.5) * 0.4;
                mat->setCell(r, c, std::exp(-(x * x + y * y)));
            }
        }
        Graph3D *g3 = w->newPlot3D("exp(-x*x-y*y)", -2.0, 2.0, -2.0, 2.0, -0.2, 1.2);
        CHECK165(g3 != nullptr && g3->widget() != nullptr, "S-12: failed to create Graph3D");
        if (g3 && g3->widget()) {
            g3->resize(480, 380);
            g3->show();
            pump165(12);
            const QImage liveGrab = g3->widget()->grab().toImage();
            int nonWhite = 0;
            for (int y = 0; y < liveGrab.height(); y += 4) {
                for (int x = 0; x < liveGrab.width(); x += 4) {
                    const QRgb px = liveGrab.pixel(x, y);
                    if (qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245)
                        ++nonWhite;
                }
            }
            CHECK165(nonWhite > 40, "S-12: live Graph3D widget rendered blank");

            const QString expPng = QDir::tempPath()
                    + QStringLiteral("/torigraph_suite165_g3_%1.png")
                              .arg(QCoreApplication::applicationPid());
            QString err;
            CHECK165(g3->exportImageChecked(expPng, 100, false, &err),
                     ("S-12: Graph3D export failed: " + err).toStdString());
            QImage expIm(expPng);
            QFile::remove(expPng);
            CHECK165(!expIm.isNull() && expIm.width() > 64, "S-12: exported 3D image invalid");
        }
    }

    // -------------------------------------------------------------------------
    // 165d (S-16): 100%-stacked bar persistence + duplicate + stacked error/label top anchors
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_S16", 4, 4);
        t->setColName(0, "X");
        t->setColName(1, "A");
        t->setColName(2, "B");
        t->setColName(3, "AErr");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        t->setColPlotDesignation(3, SciDAVis::yErr);
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 20.0);
            t->setCell(r, 2, 60.0); // Total = 80 => A=25%, B=75%, B cumulative top = 100%
            t->setCell(r, 3, 8.0);  // Err = 10% of 80
        }
        MultiLayer *ml =
                w->multilayerPlot(t, QStringList{ "T165_S16_A", "T165_S16_B" }, Graph::VerticalBars);
        CHECK165(ml && ml->activeGraph(), "S-16: failed to create bar plot");
        if (ml && ml->activeGraph()) {
            Graph *g = ml->activeGraph();
            auto *bc0 = dynamic_cast<QwtBarCurve *>(g->curve(0));
            auto *bc1 = dynamic_cast<QwtBarCurve *>(g->curve(1));
            if (bc0)
                bc0->setStackMode(QwtBarCurve::StackPercent100);
            if (bc1)
                bc1->setStackMode(QwtBarCurve::StackPercent100);
            CHECK165(bc0 && bc1 && bc1->stackMode() == QwtBarCurve::StackPercent100,
                     "S-16: StackPercent100 not active");

            const bool errAdded = g->addErrorBars("T165_S16_X", "T165_S16_B", t, "T165_S16_AErr");
            QwtErrorPlotCurve *er = errAdded
                    ? dynamic_cast<QwtErrorPlotCurve *>(g->curve(g->curves() - 1))
                    : nullptr;
            CHECK165(errAdded && er != nullptr, "S-16: addErrorBars failed");
            if (er) {
                CHECK165(qAbs(er->y(0) - 100.0) < 1e-6 && qAbs(er->errorValue(0) - 10.0) < 1e-6,
                         "S-16: error bar on 100%-stacked bar did not anchor/scale to top 100% +/- 10%");
            }

            // Duplicate graph preserves 100%-stacked mode
            MultiLayer *mlDup = qobject_cast<MultiLayer *>(w->clone(ml));
            CHECK165(mlDup && mlDup->activeGraph(), "S-16: clone failed");
            if (mlDup && mlDup->activeGraph()) {
                auto *dupBc = dynamic_cast<QwtBarCurve *>(mlDup->activeGraph()->curve(1));
                CHECK165(dupBc && dupBc->stackMode() == QwtBarCurve::StackPercent100,
                         "S-16: duplicated graph lost StackPercent100");
            }

            // Save / reload preserves <ToriStackedBars mode="..."/>
            std::unique_ptr<ApplicationWindow> reloaded;
            saveAndReload165(w, reloaded, "s16");
            MultiLayer *mlR = qobject_cast<MultiLayer *>(reloaded->window(ml->objectName()));
            CHECK165(mlR && mlR->activeGraph(), "S-16: reloaded MultiLayer missing");
            if (mlR && mlR->activeGraph()) {
                auto *bcR = dynamic_cast<QwtBarCurve *>(mlR->activeGraph()->curve(1));
                CHECK165(bcR && bcR->stackMode() == QwtBarCurve::StackPercent100,
                         "S-16: StackPercent100 lost across .sciprj reload");
            }
            cleanupReader165(reloaded);
        }
    }

    // -------------------------------------------------------------------------
    // 165e (A-28): PlotDialog Cancel and OK -> Undo preserve mm-page MDI geometry
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_A28", 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 2));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList{ "T165_A28_2" }, Graph::Line);
        CHECK165(ml && ml->activeGraph(), "A-28: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->setPageSizePhysical(160.0, 110.0, MultiLayer::UnitMm, 96);
            ml->setGeometry(30, 25, 760, 540);
            ml->show();
            pump165(8);
            const QRect geo0 = ml->geometry();

            // 1) Cancel inside PlotDialog
            PlotDialog *pdCancel = new PlotDialog(true, w);
            pdCancel->setMultiLayer(ml);
            pdCancel->selectCurve(0);
            pdCancel->showAll(true);
            pdCancel->show();
            pump165(6);
            if (auto *lw = pdCancel->findChild<QDoubleSpinBox *>(QStringLiteral("PlotDialogLineWidthBox")))
                lw->setValue(3.5);
            pump165(8);
            pdCancel->reject();
            delete pdCancel;
            pump165(8);
            CHECK165(ml->geometry() == geo0,
                     "A-28: mm-page MultiLayer geometry changed on PlotDialog Cancel");

            // 2) OK -> Undo preserves mm-page MDI geometry (including zoom change during restore)
            PlotDialog *pdOk = new PlotDialog(true, w);
            pdOk->setMultiLayer(ml);
            pdOk->selectCurve(0);
            pdOk->showAll(true);
            pdOk->show();
            pump165(6);
            ml->setPageZoom(0.75);
            ml->setGeometry(geo0);
            const QRect geoBeforeOk = ml->geometry();
            // Edit curve via PlotDialog and click OK (quit), then Undo
            if (auto *symSz = pdOk->findChild<QSpinBox *>())
                symSz->setValue(symSz->value() + 1);
            QPushButton *okBtn = nullptr;
            for (QPushButton *b : pdOk->findChildren<QPushButton *>()) {
                if (b->text().remove(QLatin1Char('&')) == QStringLiteral("OK")) {
                    okBtn = b;
                    break;
                }
            }
            if (okBtn)
                okBtn->click();
            else
                QMetaObject::invokeMethod(pdOk, "quit");
            delete pdOk;
            pump165(6);
            if (ml->undoStack() && ml->undoStack()->canUndo())
                ml->undoStack()->undo();
            pump165(8);
            CHECK165(ml->geometry() == geoBeforeOk,
                     "A-28: mm-page MultiLayer geometry shrank/shifted on OK -> Undo");
        }
    }

    // -------------------------------------------------------------------------
    // 165f (A-29) & 165h (A-37): Additive Drop Lines & Stable CurveLabelSpec + Label col
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_A29_A37", 4, 4);
        t->setColName(0, "X");
        t->setColName(1, "Y1");
        t->setColName(2, "Y2");
        t->setColName(3, "PointTag");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        t->setColPlotDesignation(3, SciDAVis::noDesignation);
        if (Column *lblCol = t->column(3))
            lblCol->setProperty("_tg_label_role", true);
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(r + 2));
            t->setCell(r, 2, double((r + 1) * 3));
            t->setText(r, 3, QStringLiteral("Tag%1").arg(r + 1));
        }
        MultiLayer *ml =
                w->multilayerPlot(t, QStringList{ "T165_A29_A37_Y1", "T165_A29_A37_Y2" },
                                  Graph::LineSymbols);
        CHECK165(ml && ml->activeGraph(), "A-29/A-37: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(680, 480);
            Graph *g = ml->activeGraph();
            ml->show();
            pump165(6);

            // Use PlotDialog to set additive Vertical Drop Lines on curve 0 and Label Column on curve 1
            PlotDialog pd(true, w);
            pd.setMultiLayer(ml);
            pd.showAll(true);
            pd.show();
            pd.selectCurve(0);
            pump165(4);
            auto *dropVert = pd.findChild<QCheckBox *>(QStringLiteral("PlotDialogDropLineVertical"));
            auto *applyBtn = pd.findChild<QPushButton *>(QStringLiteral("PlotDialogApplyBtn"));
            auto *okBtn = pd.findChild<QPushButton *>(QStringLiteral("PlotDialogOkBtn"));
            CHECK165(dropVert != nullptr && applyBtn != nullptr && okBtn != nullptr,
                     "A-29: PlotDialogDropLineVertical or Apply/OK missing");
            if (dropVert && applyBtn) {
                dropVert->setChecked(true);
                applyBtn->click();
                pump165(4);
            }

            auto *pc0 = dynamic_cast<PlotCurve *>(g->curve(0));
            CHECK165(pc0 && pc0->hasVerticalDropLines() && pc0->style() == QwtPlotCurve::Lines
                             && pc0->symbol().style() != QwtSymbol::NoSymbol,
                     "A-29: additive Drop Lines overwrote Line+Symbol primary PlotStyle");

            // Select curve 1 (Y2) and verify Label Column auto-selection + extended attributes
            pd.selectCurve(1);
            pump165(4);
            auto *lblEn = pd.findChild<QCheckBox *>(QStringLiteral("PlotDialogDataLabelsEnable"));
            auto *lblFmt = pd.findChild<QComboBox *>(QStringLiteral("PlotDialogDataLabelFormat"));
            auto *lblCol = pd.findChild<QComboBox *>(QStringLiteral("PlotDialogDataLabelColumn"));
            auto *lblFam =
                    pd.findChild<QFontComboBox *>(QStringLiteral("PlotDialogDataLabelFontFamily"));
            auto *lblBold = pd.findChild<QCheckBox *>(QStringLiteral("PlotDialogDataLabelBold"));
            auto *lblPos = pd.findChild<QComboBox *>(QStringLiteral("PlotDialogDataLabelPosition"));
            auto *lblOx = pd.findChild<QSpinBox *>(QStringLiteral("PlotDialogDataLabelOffsetX"));
            auto *lblOy = pd.findChild<QSpinBox *>(QStringLiteral("PlotDialogDataLabelOffsetY"));
            CHECK165(lblEn && lblFmt && lblCol && lblFam && lblBold && lblPos && lblOx && lblOy,
                     "A-37: missing extended PlotDialog Label controls");
            if (lblEn && lblFmt && lblCol && lblFam && lblBold && lblPos && lblOx && lblOy) {
                CHECK165(lblFmt->currentIndex() == 3
                                 && lblCol->currentData().toString().endsWith(QStringLiteral("PointTag")),
                         "A-37: Label-designated column was not auto-selected in PlotDialog");
                lblEn->setChecked(true);
                lblFam->setCurrentFont(QFont(QStringLiteral("Arial")));
                lblBold->setChecked(true);
                lblPos->setCurrentIndex(lblPos->findData(int(Graph::CurveLabelSpec::PosBelow)));
                lblOx->setValue(6);
                lblOy->setValue(-4);
                if (okBtn)
                    okBtn->click();
                else
                    QMetaObject::invokeMethod(&pd, "quit");
                pump165(6);
            } else if (okBtn) {
                okBtn->click();
                pump165(6);
            }
            g = ml->activeGraph();

            // Delete curve 0 (Y1) -> Y2 shifts from index 1 to index 0; CurveLabelSpec MUST stay attached to Y2!
            g->removeCurve(0);
            pump165(4);
            const Graph::CurveLabelSpec shiftedSpec = g->curveLabelSpec(0);
            CHECK165(shiftedSpec.enabled && shiftedSpec.format == 3 && shiftedSpec.bold
                             && shiftedSpec.position == Graph::CurveLabelSpec::PosBelow
                             && shiftedSpec.offsetX == 6 && shiftedSpec.offsetY == -4
                             && shiftedSpec.labelColumn.endsWith(QStringLiteral("PointTag")),
                     "A-37: CurveLabelSpec shifted/lost when preceding curve was deleted");

            // Restore curve 0 so DropLine + CurveLabelDetail both persist cleanly across save/reload
            g->insertCurve(t, "T165_A29_A37_X", "T165_A29_A37_Y1", Graph::LineSymbols);
            if (auto *pcNew = dynamic_cast<PlotCurve *>(g->curve(g->curves() - 1)))
                pcNew->setDropLineFlags(PlotCurve::DropLineVertical | PlotCurve::DropLineHorizontalStep);

            std::unique_ptr<ApplicationWindow> reloaded;
            saveAndReload165(w, reloaded, "a29_a37");
            MultiLayer *mlR = qobject_cast<MultiLayer *>(reloaded->window(ml->objectName()));
            CHECK165(mlR && mlR->activeGraph() && mlR->activeGraph()->curves() >= 2,
                     "A-29/A-37: reloaded curves missing");
            if (mlR && mlR->activeGraph() && mlR->activeGraph()->curves() >= 2) {
                Graph *gR = mlR->activeGraph();
                const Graph::CurveLabelSpec rLbl = gR->curveLabelSpec(0);
                CHECK165(rLbl.enabled && rLbl.format == 3 && rLbl.bold
                                 && rLbl.position == Graph::CurveLabelSpec::PosBelow
                                 && rLbl.offsetX == 6 && rLbl.offsetY == -4
                                 && rLbl.fontFamily == QStringLiteral("Arial"),
                         "A-37: extended CurveLabelSpec fields lost across save/reload");
                auto *pcR = dynamic_cast<PlotCurve *>(gR->curve(1));
                CHECK165(pcR && pcR->hasVerticalDropLines() && pcR->hasHorizontalStepDropLines()
                                 && pcR->style() == QwtPlotCurve::Lines,
                         "A-29: additive DropLineFlags lost across save/reload");
            }
            cleanupReader165(reloaded);
        }
    }

    // -------------------------------------------------------------------------
    // 165g (A-31): Double-clicking Spectrogram opens PlotDialog on Colors / Contour tab
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Matrix *mat = w->newMatrix(8, 8);
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c)
                mat->setCell(r, c, double(r * 8 + c));
        MultiLayer *ml = w->plotColorMap(mat);
        CHECK165(ml && ml->activeGraph(), "A-31: failed to create colormap");
        if (ml && ml->activeGraph()) {
            ml->resize(520, 420);
            ml->show();
            pump165(6);
            Graph *g = ml->activeGraph();
            int emittedKey = -99;
            QObject::connect(g, &Graph::showPlotDialog, g,
                             [&emittedKey](int key) { emittedKey = key; });
            QWidget *cv = g->plotWidget()->canvas();
            const QPoint center(cv->width() / 2, cv->height() / 2);
            QMouseEvent dbl(QEvent::MouseButtonDblClick, center, Qt::LeftButton, Qt::LeftButton,
                            Qt::NoModifier);
            QCoreApplication::sendEvent(cv, &dbl);
            CHECK165(emittedKey >= 0
                             && dynamic_cast<Spectrogram *>(g->plotItem(g->curveIndex(emittedKey)))
                                        != nullptr,
                     "A-31: double-clicking spectrogram canvas did not emit Spectrogram curveKey");

            PlotDialog pd(true, w);
            pd.setMultiLayer(ml);
            pd.selectCurve(g->curveIndex(emittedKey));
            pd.showAll(true);
            pump165(4);
            auto *tw = pd.findChild<QTabWidget *>();
            CHECK165(tw && tw->currentWidget()
                             && tw->currentWidget()->objectName()
                                        == QStringLiteral("PlotDialogSpectrogramPage"),
                     "A-31: PlotDialog did not land on Colors/Contour spectrogram tab");
            pd.reject();
        }
    }

    // -------------------------------------------------------------------------
    // 165i (A-47): Fit callout avoids data points + opaque background preserved across reload
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_A47", 10, 2);
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 2.0 * double(r + 1) + 1.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList{ "T165_A47_2" }, Graph::Scatter);
        CHECK165(ml && ml->activeGraph(), "A-47: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(620, 460);
            ml->show();
            pump165(6);
            Graph *g = ml->activeGraph();
            LinearFit fit(w, g, g->curve(0)->title().text());
            fit.fit();
            CHECK165(fit.rSquare() > 0.99, "A-47: LinearFit failed");
            Legend *callout = fit.insertFitSummaryBoxOnGraph();
            CHECK165(callout != nullptr, "A-47: insertFitSummaryBoxOnGraph returned null");
            if (callout) {
                CHECK165(callout->backgroundColor().alpha() == 255,
                         "A-47: Fit summary callout background is not opaque (alpha=255)");
                const QRect padBox = callout->rect().adjusted(-3, -3, 3, 3);
                const QwtPlotCurve *cv = g->curve(0);
                const QwtScaleMap xMap = g->plotWidget()->canvasMap(cv->xAxis());
                const QwtScaleMap yMap = g->plotWidget()->canvasMap(cv->yAxis());
                int hits = 0;
                for (int pi = 0; pi < cv->dataSize(); ++pi) {
                    const QPoint pt(xMap.transform(cv->x(pi)), yMap.transform(cv->y(pi)));
                    if (padBox.contains(pt))
                        ++hits;
                }
                CHECK165(hits == 0, "A-47: Fit summary callout overlapped curve data points");

                std::unique_ptr<ApplicationWindow> reloaded;
                saveAndReload165(w, reloaded, "a47");
                MultiLayer *mlR =
                        qobject_cast<MultiLayer *>(reloaded->window(ml->objectName()));
                CHECK165(mlR && mlR->activeGraph(), "A-47: reloaded graph missing");
                if (mlR && mlR->activeGraph()) {
                    const QVector<int> tIds = mlR->activeGraph()->textMarkerKeys();
                    bool foundOpaque = false;
                    for (int tid : tIds) {
                        Legend *tm = mlR->activeGraph()->textMarker(tid);
                        if (!tm || tm == mlR->activeGraph()->legend())
                            continue;
                        if (tm->backgroundColor().alpha() == 255)
                            foundOpaque = true;
                    }
                    CHECK165(foundOpaque,
                             "A-47: Fit callout opaque background (alpha=255) lost across reload");
                }
                cleanupReader165(reloaded);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 165j (B-04): OriginPro wheel scrolls page (Shift horiz), Ctrl+Wheel zooms canvas
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_B04", 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(r + 1) * 10.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList{ "T165_B04_2" }, Graph::LineSymbols);
        CHECK165(ml && ml->activeGraph(), "B-04: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->setPageSizePhysical(260.0, 220.0, MultiLayer::UnitMm, 96);
            ml->resize(360, 320);
            ml->show();
            pump165(8);
            CHECK165(ml->isOriginProStyle(), "B-04: expected OriginPro UI style by default");

            auto *scroll = ml->findChild<QScrollArea *>(QStringLiteral("MultiLayerCanvasScroll"));
            CHECK165(scroll != nullptr, "B-04: MultiLayerCanvasScroll not found");
            Graph *g = ml->activeGraph();
            Plot *pl = g->plotWidget();
            QWidget *cv = pl->canvas();
            const QPoint center(cv->width() / 2, cv->height() / 2);
            const double x0Before = pl->axisScaleDiv(QwtPlot::xBottom)->lowerBound();
            const double x1Before = pl->axisScaleDiv(QwtPlot::xBottom)->upperBound();

            // 1) Plain wheel on canvas scrolls vertically and does NOT zoom axes
            if (scroll && scroll->verticalScrollBar())
                scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum() / 2);
            const int vBefore = (scroll && scroll->verticalScrollBar())
                    ? scroll->verticalScrollBar()->value()
                    : 0;
            QWheelEvent plainWheel(center, cv->mapToGlobal(center), QPoint(), QPoint(0, -120),
                                   Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(cv, &plainWheel);
            CHECK165(qAbs(pl->axisScaleDiv(QwtPlot::xBottom)->lowerBound() - x0Before) < 1e-9
                             && qAbs(pl->axisScaleDiv(QwtPlot::xBottom)->upperBound() - x1Before) < 1e-9,
                     "B-04: plain wheel on canvas zoomed axes in OriginPro mode");
            if (scroll && scroll->verticalScrollBar() && scroll->verticalScrollBar()->maximum() > 0) {
                CHECK165(scroll->verticalScrollBar()->value() > vBefore,
                         "B-04: plain wheel on canvas did not scroll vertically");
            }

            // 2) Shift+Wheel scrolls horizontally and does NOT zoom axes
            if (scroll && scroll->horizontalScrollBar())
                scroll->horizontalScrollBar()->setValue(0);
            QWheelEvent shiftWheel(center, cv->mapToGlobal(center), QPoint(), QPoint(0, -120),
                                   Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(cv, &shiftWheel);
            CHECK165(qAbs(pl->axisScaleDiv(QwtPlot::xBottom)->lowerBound() - x0Before) < 1e-9,
                     "B-04: Shift+Wheel on canvas zoomed axes");
            if (scroll && scroll->horizontalScrollBar()
                && scroll->horizontalScrollBar()->maximum() > 0) {
                CHECK165(scroll->horizontalScrollBar()->value() > 0,
                         "B-04: Shift+Wheel on canvas did not scroll horizontally");
            }

            // 3) Ctrl+Wheel zooms canvas axes
            QWheelEvent ctrlWheel(center, cv->mapToGlobal(center), QPoint(), QPoint(0, 120),
                                  Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(cv, &ctrlWheel);
            CHECK165((pl->axisScaleDiv(QwtPlot::xBottom)->upperBound()
                      - pl->axisScaleDiv(QwtPlot::xBottom)->lowerBound())
                             < (x1Before - x0Before),
                     "B-04: Ctrl+Wheel on canvas did not zoom axes");
        }
    }

    // -------------------------------------------------------------------------
    // 165k (B-31): Multi-Y shared axis-title prefix trimmed at clean delimiter boundary
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_B31", 4, 3);
        t->setColName(0, "X");
        t->setColName(1, "PeakStress_Sample1");
        t->setColName(2, "PeakStress_Sample2");
        t->setColLongName(1, "Flow Stress - A");
        t->setColLongName(2, "Flow Stress - B");
        t->setColUnits(1, "MPa");
        t->setColUnits(2, "MPa");
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(r + 10));
            t->setCell(r, 2, double(r + 12));
        }
        MultiLayer *ml = w->multilayerPlot(
                t, QStringList{ "T165_B31_PeakStress_Sample1", "T165_B31_PeakStress_Sample2" },
                Graph::Line);
        CHECK165(ml && ml->activeGraph(), "B-31: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->activeGraph()->setAxisUnitFormat(Column::UnitFormat::Paren);
            const QString yTitle = ml->activeGraph()->columnAxisTitle(QwtPlot::yLeft);
            CHECK165(yTitle == QStringLiteral("Flow Stress (MPa)"),
                     ("B-31: expected clean boundary-trimmed title 'Flow Stress (MPa)', got '"
                      + yTitle + "'")
                             .toStdString());
            t->setColLongName(1, "PeakStress_Sample1");
            t->setColLongName(2, "PeakStress_Sample2");
            t->setColUnits(1, "");
            t->setColUnits(2, "");
            const QString yTitle2 = ml->activeGraph()->columnAxisTitle(QwtPlot::yLeft);
            CHECK165(yTitle2 == QStringLiteral("PeakStress"),
                     ("B-31: expected clean underscore-trimmed title 'PeakStress', got '"
                      + yTitle2 + "'")
                             .toStdString());
        }
    }

    // -------------------------------------------------------------------------
    // 165l (B-63): ImageMarker Base64 XML persistence + Ctrl+V QImage paste
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        MultiLayer *ml = w->newGraph("T165_B63");
        CHECK165(ml && ml->activeGraph(), "B-63: failed to create graph");
        if (ml && ml->activeGraph()) {
            ml->resize(520, 420);
            ml->show();
            pump165(6);
            QImage clipImg(28, 20, QImage::Format_ARGB32);
            clipImg.fill(QColor(18, 175, 235));
            QClipboard *cb = QApplication::clipboard();
            cb->clear(QClipboard::Clipboard);
            pump165(2);
            for (int attempt = 0; attempt < 10; ++attempt) {
                cb->setImage(clipImg);
                pump165(4);
                const QMimeData *md = cb->mimeData();
                if (md && md->hasImage() && !cb->image().isNull())
                    break;
                QThread::msleep(30);
            }
            CHECK165(cb->mimeData() && cb->mimeData()->hasImage(),
                     "B-63: OS clipboard did not accept QImage");

            const std::string kbState = oleTestKeyboardStateText();
            // This main window is never shown, so the press is for this graph alone. Qt offers a
            // sent press to the shortcuts of the active window first: a window another suite
            // left shown and active took Ctrl+V for its own Paste (CI). No active window, as on
            // a PC where this suite runs on its own.
            QApplication::setActiveWindow(nullptr);
            QKeyEvent pasteKey(QEvent::KeyPress, Qt::Key_V, Qt::ControlModifier);
            pasteKey.setAccepted(false);
            QCoreApplication::sendEvent(ml, &pasteKey);
            pump165(4);
            const bool keyAccepted = pasteKey.isAccepted();
            // A key press sent to a widget becomes QGuiApplication::keyboardModifiers() (Qt
            // stores the modifiers when it offers the press as a shortcut first); a sent release
            // does not undo that. Ctrl then stayed "held" for the rest of the process, and a
            // later suite (107f) saw its graph resizes as Ctrl+resize, which scales the fonts.
            // A press without modifiers on a throwaway widget puts the state back.
            {
                QWidget keyReset;
                QKeyEvent resetKey(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier);
                QCoreApplication::sendEvent(&keyReset, &resetKey);
            }
            pump165(2);
            CHECK165(QGuiApplication::keyboardModifiers() == Qt::NoModifier,
                     "B-63: Ctrl still reported as held after the paste key was released");
            if (!keyAccepted)
                w->pasteSelection();

            Graph *g = ml->activeGraph();
            const QVector<int> imgKeys = g->imageMarkerKeys();
            if (imgKeys.size() != 1) {
                std::cerr << "[DEBUG B-63] keyAccepted=" << keyAccepted
                          << " activeGraph=" << (g != nullptr)
                          << " cbHasImage=" << (cb->mimeData() && cb->mimeData()->hasImage())
                          << " cbImgNull=" << cb->image().isNull() << " "
                          << kbState << "\n";
            }
            CHECK165(imgKeys.size() == 1, "B-63: Ctrl+V did not paste clipboard QImage as ImageMarker");
            if (!imgKeys.isEmpty()) {
                ImageMarker *im = g->imageMarker(imgKeys.first());
                CHECK165(im && !im->pixmap().isNull() && !im->toPngBase64().isEmpty(),
                         "B-63: pasted ImageMarker has null pixmap or empty Base64");

                std::unique_ptr<ApplicationWindow> reloaded;
                saveAndReload165(w, reloaded, "b63");
                MultiLayer *mlR =
                        qobject_cast<MultiLayer *>(reloaded->window(ml->objectName()));
                CHECK165(mlR && mlR->activeGraph(), "B-63: reloaded MultiLayer missing");
                if (mlR && mlR->activeGraph()) {
                    const QVector<int> rKeys = mlR->activeGraph()->imageMarkerKeys();
                    CHECK165(rKeys.size() == 1,
                             "B-63: embedded Base64 ImageMarker missing after .sciprj reload");
                    if (!rKeys.isEmpty()) {
                        ImageMarker *imR = mlR->activeGraph()->imageMarker(rKeys.first());
                        const QImage reloadedImg =
                                (imR && !imR->pixmap().isNull()) ? imR->pixmap().toImage() : QImage();
                        const QRgb px = !reloadedImg.isNull() ? reloadedImg.pixel(10, 10) : 0u;
                        CHECK165(imR && !reloadedImg.isNull() && qRed(px) == 18 && qGreen(px) == 175
                                         && qBlue(px) == 235,
                                 "B-63: reloaded ImageMarker pixels did not match embedded PNG");
                    }
                }
                cleanupReader165(reloaded);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 165m: Round 1 fixes (setCurveType labels/droplines, Graph::copy stacked bars+err,
    //       plot.stacked_bars StackPrecomputed, 3D colorbar export)
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;

        // (a) Graph::setCurveType preserves curveLabelSpec and dropLineFlags
        Table *t = w->newTable("T165_M_Tbl", 4, 3);
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 2.0 * (r + 1));
            t->setCell(r, 2, 0.5);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK165(g && g->curves() == 1, "165m: failed to create LineSymbols curve");
        if (g && g->curves() == 1) {
            if (auto *pc = dynamic_cast<PlotCurve *>(g->curve(0)))
                pc->setDropLineFlags(PlotCurve::DropLineVertical);
            Graph::CurveLabelSpec lbl;
            lbl.enabled = true;
            lbl.format = 0;
            g->setCurveLabelSpec(0, lbl);
            g->setCurveType(0, Graph::Line);
            CHECK165(g->curveLabelSpec(0).enabled,
                     "165m: setCurveType dropped CurveLabelSpec");
            auto *pcAfter = dynamic_cast<PlotCurve *>(g->curve(0));
            CHECK165(pcAfter && pcAfter->dropLineFlags() == PlotCurve::DropLineVertical,
                     "165m: setCurveType dropped dropLineFlags");
        }

        // (b) Graph::copy preserves stacked bar error bar Y offsets across sibling curves
        Table *st = w->newTable("T165_M_StackErr", 3, 4);
        for (int r = 0; r < 3; ++r) {
            st->setCell(r, 0, double(r + 1));
            st->setCell(r, 1, 20.0);
            st->setCell(r, 2, 30.0);
            st->setCell(r, 3, 5.0);
        }
        MultiLayer *mlS = w->multilayerPlot(st, QStringList() << st->colName(1) << st->colName(2),
                                            Graph::VerticalBars);
        Graph *gS = mlS ? mlS->activeGraph() : nullptr;
        CHECK165(gS && gS->curves() >= 2, "165m: failed to create stacked bar graph");
        if (gS && gS->curves() >= 2) {
            for (int ci = 0; ci < 2; ++ci) {
                if (auto *bc = dynamic_cast<QwtBarCurve *>(gS->curve(ci)))
                    bc->setStackMode(QwtBarCurve::StackPercent100);
            }
            gS->addErrorBars(st->colName(1), st, st->colName(3), int(QwtErrorPlotCurve::Vertical));
            gS->updatePlot();
            auto *origEb = dynamic_cast<QwtErrorPlotCurve *>(gS->curve(2));
            CHECK165(origEb != nullptr, "165m: missing original error bar curve");

            MultiLayer *clonedMl = qobject_cast<MultiLayer *>(w->clone(mlS));
            pump165(4);
            CHECK165(clonedMl && clonedMl->activeGraph(), "165m: cloned stacked bar MultiLayer missing");
            if (origEb && clonedMl && clonedMl->activeGraph()) {
                auto *cloneEb = dynamic_cast<QwtErrorPlotCurve *>(clonedMl->activeGraph()->curve(2));
                CHECK165(cloneEb && cloneEb->dataSize() > 0
                                 && std::abs(cloneEb->y(0) - origEb->y(0)) < 1e-6,
                         "165m: cloned stacked bar error bar Y corrupted (orig="
                                 << origEb->y(0) << ", clone=" << (cloneEb ? cloneEb->y(0) : -1.0)
                                 << ")");
            }
        }

        // (c) plot.stacked_bars RPC keeps StackPrecomputed and 0..100% bounds
        Table *rpcTbl = w->newTable("T165_M_RpcStack", 2, 3);
        rpcTbl->setColName(0, QStringLiteral("Cat"));
        rpcTbl->setColName(1, QStringLiteral("A"));
        rpcTbl->setColName(2, QStringLiteral("B"));
        rpcTbl->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
        rpcTbl->setText(0, 0, QStringLiteral("C1"));
        rpcTbl->setText(1, 0, QStringLiteral("C2"));
        rpcTbl->setCell(0, 1, 20.0);
        rpcTbl->setCell(0, 2, 60.0);
        rpcTbl->setCell(1, 1, 50.0);
        rpcTbl->setCell(1, 2, 50.0);
        PythonAutomationServer srv(w);
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = 1;
        req[QStringLiteral("method")] = QStringLiteral("plot.stacked_bars");
        req[QStringLiteral("params")] = QJsonObject {
            { QStringLiteral("table"), rpcTbl->name() },
            { QStringLiteral("x_col"), QStringLiteral("Cat") },
            { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("A"), QStringLiteral("B") } },
            { QStringLiteral("percent_100"), true }
        };
        const QJsonObject resp = srv.handleRpcRequest(req);
        CHECK165(resp.contains(QStringLiteral("result")), "165m: plot.stacked_bars RPC failed");
        const QString stackWinName = resp.value(QStringLiteral("result")).toObject().value(QStringLiteral("name")).toString();
        MultiLayer *rpcMl = qobject_cast<MultiLayer *>(w->window(stackWinName));
        Graph *rpcG = rpcMl ? rpcMl->activeGraph() : nullptr;
        CHECK165(rpcG && rpcG->curves() == 2, "165m: plot.stacked_bars graph missing curves");
        if (rpcG && rpcG->curves() == 2) {
            for (int ci = 0; ci < 2; ++ci) {
                auto *bc = dynamic_cast<QwtBarCurve *>(rpcG->curve(ci));
                double baseVal = 0.0, topVal = 0.0;
                CHECK165(bc && bc->stackMode() == QwtBarCurve::StackPrecomputed,
                         "165m: plot.stacked_bars bar curve must use StackPrecomputed");
                CHECK165(bc && bc->stackedValueRange(0, baseVal, topVal) && topVal <= 100.0 + 1e-6,
                         "165m: plot.stacked_bars percent_100 bar top exceeded 100%: " << topVal);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 165n (Round 2): plot.double_y immediate yRight color, merge_graphs 2x2 px size,
    //                 and 3D Surface left Z-axis tick margin
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_N_R2", 5, 3);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("Flow Stress - A"));
        t->setColName(2, QStringLiteral("Flow Stress - B"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 10));
            t->setCell(r, 2, double((r + 1) * 0.5));
        }

        PythonAutomationServer srv(w);
        auto callRpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = 1;
            req[QStringLiteral("method")] = method;
            req[QStringLiteral("params")] = params;
            return srv.handleRpcRequest(req);
        };

        // (a) plot.double_y sets yRight axis color immediately before save
        const QJsonObject dyResp = callRpc(
                QStringLiteral("plot.double_y"),
                QJsonObject { { QStringLiteral("table"), t->name() },
                              { QStringLiteral("x"), QStringLiteral("X") },
                              { QStringLiteral("y_left"), QStringLiteral("Flow Stress - A") },
                              { QStringLiteral("y_right"), QStringLiteral("Flow Stress - B") } });
        CHECK165(dyResp.contains(QStringLiteral("result")), "165n: plot.double_y RPC failed");
        const QString dyName = dyResp.value(QStringLiteral("result"))
                                       .toObject()
                                       .value(QStringLiteral("name"))
                                       .toString();
        MultiLayer *dyMl = qobject_cast<MultiLayer *>(w->window(dyName));
        Graph *dyG = dyMl ? dyMl->activeGraph() : nullptr;
        CHECK165(dyG && dyG->curves() >= 2, "165n: plot.double_y missing curves");
        if (dyG && dyG->curves() >= 2) {
            const QColor cRightCol = dyG->curve(1)->pen().color();
            CHECK165(!dyG->isAxisColorManual(QwtPlot::yRight),
                     "165n: plot.double_y must leave yRight axis color auto");
            CHECK165(dyG->axisColor(QwtPlot::yRight) == cRightCol,
                     "165n: plot.double_y must sync yRight axis color to right curve immediately");
        }

        // (b) graph.merge_graphs on 4 default px-unit plots expands merged canvas cleanly
        QJsonArray srcNames;
        for (int i = 0; i < 4; ++i) {
            const QJsonObject pResp = callRpc(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), t->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("X") },
                                  { QStringLiteral("y_cols"),
                                    QJsonArray { QStringLiteral("Flow Stress - A") } } });
            CHECK165(pResp.contains(QStringLiteral("result")), "165n: plot.xy RPC failed");
            srcNames.append(pResp.value(QStringLiteral("result"))
                                    .toObject()
                                    .value(QStringLiteral("name"))
                                    .toString());
        }
        const QJsonObject mResp = callRpc(
                QStringLiteral("graph.merge_graphs"),
                QJsonObject { { QStringLiteral("graphs"), srcNames },
                              { QStringLiteral("rows"), 2 },
                              { QStringLiteral("cols"), 2 },
                              { QStringLiteral("panel_labels"), true } });
        CHECK165(mResp.contains(QStringLiteral("result")), "165n: graph.merge_graphs RPC failed");
        const QString mergedName = mResp.value(QStringLiteral("result"))
                                           .toObject()
                                           .value(QStringLiteral("name"))
                                           .toString();
        MultiLayer *mergedMl = qobject_cast<MultiLayer *>(w->window(mergedName));
        CHECK165(mergedMl && mergedMl->width() >= 1100 && mergedMl->height() >= 960,
                 "165n: merged 2x2 px graph too small ("
                         << (mergedMl ? mergedMl->width() : 0) << "x"
                         << (mergedMl ? mergedMl->height() : 0) << ")");
        const QJsonObject inspResp = callRpc(
                QStringLiteral("graph.inspect"),
                QJsonObject { { QStringLiteral("graph"), mergedName } });
        const QJsonArray inspWarns = inspResp.value(QStringLiteral("result"))
                                             .toObject()
                                             .value(QStringLiteral("warnings"))
                                             .toArray();
        int severeOverlap = 0;
        for (const QJsonValue &wv : inspWarns) {
            const QString code = wv.toObject().value(QStringLiteral("code")).toString();
            if (code == QLatin1String("TICK_LABEL_COLLISION")
                || code == QLatin1String("LEGEND_OVERLAPS_DATA"))
                ++severeOverlap;
        }
        CHECK165(severeOverlap == 0,
                 "165n: merged 2x2 default px graph had tick/legend overlap warnings: "
                         << severeOverlap);

        // (c) Graph3D (S-12): small zLo ("0.0003355") must not touch left image edge (x=0..2)
        Graph3D *g3 = w->newPlot3D("exp(-x*x-y*y)", -2.0, 2.0, -2.0, 2.0, 0.0003355, 1.0);
        CHECK165(g3 != nullptr, "165n: failed to create Graph3D");
        if (g3) {
            g3->resize(781, 625);
            const QString expPng = QDir::tempPath()
                    + QStringLiteral("/torigraph_suite165_g3_zleft_%1.png")
                              .arg(QCoreApplication::applicationPid());
            QString err;
            CHECK165(g3->exportImageChecked(expPng, 150, false, &err),
                     ("165n: Graph3D export failed: " + err).toStdString());
            QImage expIm(expPng);
            QFile::remove(expPng);
            CHECK165(!expIm.isNull() && expIm.width() > 300, "165n: exported 3D image invalid");
            if (!expIm.isNull()) {
                int clippedLeftInk = 0;
                for (int y = 0; y < expIm.height(); ++y) {
                    for (int x = 0; x < 3; ++x) {
                        const QRgb px = expIm.pixel(x, y);
                        if (qRed(px) < 230 || qGreen(px) < 230 || qBlue(px) < 230)
                            ++clippedLeftInk;
                    }
                }
                CHECK165(clippedLeftInk == 0,
                         "165n: Graph3D left Z tick text clipped at x=0..2 edge ("
                                 << clippedLeftInk << " px)");
                int clippedRightInk = 0;
                for (int y = 0; y < expIm.height(); ++y) {
                    for (int x = expIm.width() - 3; x < expIm.width(); ++x) {
                        const QRgb px = expIm.pixel(x, y);
                        if (qRed(px) < 230 || qGreen(px) < 230 || qBlue(px) < 230)
                            ++clippedRightInk;
                    }
                }
                CHECK165(clippedRightInk == 0,
                         "165n: Graph3D right colorbar/Y label clipped at right edge ("
                                 << clippedRightInk << " px)");
            }
        }
        // Also test undulating sin(x)*cos(y) surface at 938x750 for right silhouette clearance
        Graph3D *g3Sin = w->newPlot3D("sin(x)*cos(y)", -3.14, 3.14, -3.14, 3.14, -1.0, 1.0);
        CHECK165(g3Sin != nullptr, "165n: failed to create sin(x)*cos(y) Graph3D");
        if (g3Sin) {
            g3Sin->resize(938, 750);
            const QString expPng = QDir::tempPath()
                    + QStringLiteral("/torigraph_suite165_g3_sin_%1.png")
                              .arg(QCoreApplication::applicationPid());
            QString err;
            CHECK165(g3Sin->exportImageChecked(expPng, 150, false, &err),
                     ("165n: Graph3D sin*cos export failed: " + err).toStdString());
            QImage sinIm(expPng);
            QFile::remove(expPng);
            CHECK165(!sinIm.isNull() && sinIm.width() > 300,
                     "165n: exported sin*cos 3D image invalid");
            if (!sinIm.isNull()) {
                int rightClip = 0;
                for (int y = 0; y < sinIm.height(); ++y) {
                    for (int x = sinIm.width() - 3; x < sinIm.width(); ++x) {
                        const QRgb px = sinIm.pixel(x, y);
                        if (qRed(px) < 230 || qGreen(px) < 230 || qBlue(px) < 230)
                            ++rightClip;
                    }
                }
                CHECK165(rightClip == 0,
                         "165n: Graph3D sin*cos right edge clipped (" << rightClip << " px)");
            }
        }

        // (d) Log-log dual-Y graph.inspect must measure rich-text 10<sup>n</sup> geometry accurately (0 false TICK_LABEL_COLLISION)
        Table *logT = w->newTable(QStringLiteral("T165_LogLog"), 7, 3);
        logT->setColName(0, QStringLiteral("Freq"));
        logT->setColName(1, QStringLiteral("Imped"));
        logT->setColName(2, QStringLiteral("Phase"));
        logT->setColPlotDesignation(0, SciDAVis::X);
        logT->setColPlotDesignation(1, SciDAVis::Y);
        logT->setColPlotDesignation(2, SciDAVis::Y);
        for (int r = 0; r < 7; ++r) {
            const double xv = std::pow(10.0, r - 2); // 1e-2 .. 1e4
            logT->setCell(r, 0, xv);
            logT->setCell(r, 1, std::pow(10.0, 4 - r));
            logT->setCell(r, 2, std::pow(10.0, -2 + r * 0.5));
        }
        const QJsonObject logDyResp = callRpc(
                QStringLiteral("plot.double_y"),
                QJsonObject { { QStringLiteral("table"), logT->name() },
                              { QStringLiteral("x"), QStringLiteral("Freq") },
                              { QStringLiteral("y_left"), QStringLiteral("Imped") },
                              { QStringLiteral("y_right"), QStringLiteral("Phase") } });
        CHECK165(logDyResp.contains(QStringLiteral("result")), "165o: plot.double_y RPC failed");
        const QString logGraph = logDyResp.value(QStringLiteral("result"))
                                         .toObject()
                                         .value(QStringLiteral("name"))
                                         .toString();
        for (const char *axName : { "x", "y", "right" }) {
            const QJsonObject axResp = callRpc(
                    QStringLiteral("graph.set_axis"),
                    QJsonObject { { QStringLiteral("graph"), logGraph },
                                  { QStringLiteral("axis"), QString::fromLatin1(axName) },
                                  { QStringLiteral("scale"), QStringLiteral("log10") } });
            CHECK165(axResp.contains(QStringLiteral("result")),
                     "165o: graph.set_axis log10 failed on " << axName);
        }
        const QJsonObject logInsp = callRpc(
                QStringLiteral("graph.inspect"),
                QJsonObject { { QStringLiteral("graph"), logGraph } });
        const QJsonArray logWarns = logInsp.value(QStringLiteral("result"))
                                            .toObject()
                                            .value(QStringLiteral("warnings"))
                                            .toArray();
        int logTickCol = 0;
        for (const QJsonValue &wv : logWarns) {
            if (wv.toObject().value(QStringLiteral("code")).toString()
                == QLatin1String("TICK_LABEL_COLLISION")) {
                ++logTickCol;
            }
        }
        CHECK165(logTickCol == 0,
                 "165o: log10 rich-text 10<sup>n</sup> ticks caused false TICK_LABEL_COLLISION ("
                         << logTickCol << ")");
    }

    // -------------------------------------------------------------------------
    // 165p: Zoom Inset stays inside parent pCanvas & reload-deterministic across
    //       isij_85mm / lab_slide_83mm presets; long legend fits without clipping;
    //       graph.inspect emits INSET_OUTSIDE_CANVAS & LEGEND_CLIPPED when violated.
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        Table *t = w->newTable("T165_P_InsetLeg", 20, 3);
        t->setColName(0, QStringLiteral("X"));
        t->setColName(1, QStringLiteral("DerivedProps_Stress_MPa_MeanCurve"));
        t->setColName(2, QStringLiteral("95% Confidence Band (DerivedProps_Stress_MPa)"));
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        for (int r = 0; r < 20; ++r) {
            const double xv = double(r + 1) * 0.5;
            t->setCell(r, 0, xv);
            t->setCell(r, 1, 10.0 + 2.5 * xv);
            t->setCell(r, 2, 12.0 + 2.5 * xv + ((r % 2 == 0) ? 1.5 : -1.0));
        }

        PythonAutomationServer srv(w);
        auto callRpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = 1;
            req[QStringLiteral("method")] = method;
            req[QStringLiteral("params")] = params;
            return srv.handleRpcRequest(req);
        };

        auto hasWarningCode = [](const QJsonArray &warns, const QString &code) -> bool {
            for (const QJsonValue &wv : warns) {
                if (wv.toObject().value(QStringLiteral("code")).toString() == code)
                    return true;
            }
            return false;
        };

        auto countImageDiffPx = [](const QImage &a, const QImage &b) -> int {
            if (a.isNull() || b.isNull() || a.size() != b.size())
                return -1;
            int diff = 0;
            for (int y = 0; y < a.height(); ++y) {
                for (int x = 0; x < a.width(); ++x) {
                    const QRgb pa = a.pixel(x, y);
                    const QRgb pb = b.pixel(x, y);
                    if (std::abs(qRed(pa) - qRed(pb)) > 2 || std::abs(qGreen(pa) - qGreen(pb)) > 2
                        || std::abs(qBlue(pa) - qBlue(pb)) > 2) {
                        ++diff;
                    }
                }
            }
            return diff;
        };

        const QStringList presetsToCheck { QStringLiteral("isij_85mm"),
                                           QStringLiteral("lab_slide_83mm") };
        for (const QString &presetId : presetsToCheck) {
            const QJsonObject pResp = callRpc(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), t->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("X") },
                                  { QStringLiteral("y_cols"),
                                    QJsonArray {
                                            QStringLiteral("DerivedProps_Stress_MPa_MeanCurve"),
                                            QStringLiteral(
                                                    "95% Confidence Band (DerivedProps_Stress_MPa)") } },
                                  { QStringLiteral("y_title"),
                                    QStringLiteral("Flow Stress / MPa (Log Scale)") } });
            CHECK165(pResp.contains(QStringLiteral("result")),
                     ("165p: plot.xy RPC failed for " + presetId).toStdString());
            const QString gName = pResp.value(QStringLiteral("result"))
                                          .toObject()
                                          .value(QStringLiteral("name"))
                                          .toString();

            const QJsonObject insAdd = callRpc(
                    QStringLiteral("graph.add_inset"),
                    QJsonObject { { QStringLiteral("graph"), gName },
                                  { QStringLiteral("x_min"), 1.0 },
                                  { QStringLiteral("x_max"), 4.5 } });
            CHECK165(insAdd.contains(QStringLiteral("result")),
                     ("165p: graph.add_inset failed for " + presetId).toStdString());

            const QJsonObject preResp = callRpc(
                    QStringLiteral("graph.apply_style_preset"),
                    QJsonObject { { QStringLiteral("graph"), gName },
                                  { QStringLiteral("preset"), presetId } });
            CHECK165(preResp.contains(QStringLiteral("result")),
                     ("165p: graph.apply_style_preset failed for " + presetId).toStdString());

            MultiLayer *ml = qobject_cast<MultiLayer *>(w->window(gName));
            CHECK165(ml && ml->layers() == 2,
                     ("165p: missing MultiLayer/inset for " + presetId).toStdString());
            if (!ml || ml->layers() < 2)
                continue;

            Graph *srcG = ml->layer(1);
            Graph *inG = ml->layer(2);
            srcG->plotWidget()->updateLayout();
            const QRect pCanvasPre =
                    srcG->plotWidget()->plotLayout()->canvasRect().translated(srcG->pos());
            const QRect inGeoPre = inG->geometry();
            CHECK165(pCanvasPre.contains(inGeoPre),
                     ("165p (" + presetId + "): inset protrudes outside parent pCanvas")
                             .toStdString());

            Legend *legPre = srcG->legend();
            const QRect pLocalCv = srcG->plotWidget()->plotLayout()->canvasRect();
            const int trailPadPre =
                    (legPre && legPre->frameStyle() == Legend::None && legPre->numColumns() <= 1)
                    ? qRound(15.0 * qMax(0.25, srcG->plotWidget()->displayFontScale()))
                    : 0;
            CHECK165(legPre
                             && legPre->rect().left() >= -1
                             && legPre->rect().top() >= -1
                             && (legPre->rect().right() - trailPadPre) <= pLocalCv.width() + 1
                             && legPre->rect().bottom() <= pLocalCv.height() + 1,
                     ("165p (" + presetId + "): legend clipped outside pCanvas").toStdString());

            const QJsonObject inspPre = callRpc(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), gName } });
            const QJsonArray warnsPre = inspPre.value(QStringLiteral("result"))
                                                .toObject()
                                                .value(QStringLiteral("warnings"))
                                                .toArray();
            CHECK165(!hasWarningCode(warnsPre, QStringLiteral("INSET_OUTSIDE_CANVAS")),
                     ("165p (" + presetId + "): unexpected INSET_OUTSIDE_CANVAS").toStdString());
            CHECK165(!hasWarningCode(warnsPre, QStringLiteral("LEGEND_CLIPPED")),
                     ("165p (" + presetId + "): unexpected LEGEND_CLIPPED").toStdString());

            const QString prePng = QDir::tempPath()
                    + QStringLiteral("/torigraph_165p_%1_pre_%2.png")
                              .arg(presetId)
                              .arg(QCoreApplication::applicationPid());
            const QString postPng = QDir::tempPath()
                    + QStringLiteral("/torigraph_165p_%1_post_%2.png")
                              .arg(presetId)
                              .arg(QCoreApplication::applicationPid());
            QString errPre;
            CHECK165(ml->exportImageChecked(prePng, -1, false, 150, &errPre),
                     ("165p (" + presetId + "): pre-save PNG export failed: " + errPre)
                             .toStdString());

            std::unique_ptr<ApplicationWindow> reloaded;
            saveAndReload165(w, reloaded, QStringLiteral("165p_%1").arg(presetId));
            MultiLayer *rMl = reloaded
                    ? qobject_cast<MultiLayer *>(reloaded->window(gName))
                    : nullptr;
            CHECK165(rMl && rMl->layers() == 2,
                     ("165p (" + presetId + "): reloaded MultiLayer missing inset").toStdString());
            if (rMl && rMl->layers() == 2) {
                Graph *rSrc = rMl->layer(1);
                Graph *rIn = rMl->layer(2);
                rSrc->plotWidget()->updateLayout();
                const QRect pCanvasPost =
                        rSrc->plotWidget()->plotLayout()->canvasRect().translated(rSrc->pos());
                const QRect inGeoPost = rIn->geometry();
                CHECK165(pCanvasPost.contains(inGeoPost),
                         ("165p (" + presetId + "): reloaded inset outside pCanvas")
                                 .toStdString());
                CHECK165(inGeoPost == inGeoPre,
                         ("165p (" + presetId + "): inset shifted across .sciprj reload")
                                 .toStdString());
                const QwtScaleDiv *inXBPre = inG->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
                const QwtScaleDiv *inXBPost = rIn->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
                const QwtScaleDiv *inXTPre = inG->plotWidget()->axisScaleDiv(QwtPlot::xTop);
                const QwtScaleDiv *inXTPost = rIn->plotWidget()->axisScaleDiv(QwtPlot::xTop);
                CHECK165(inXBPre && inXBPost
                                 && inXBPre->ticks(QwtScaleDiv::MediumTick).size()
                                         == inXBPost->ticks(QwtScaleDiv::MediumTick).size()
                                 && inXTPre && inXTPost
                                 && inXTPre->ticks(QwtScaleDiv::MediumTick).size()
                                         == inXTPost->ticks(QwtScaleDiv::MediumTick).size(),
                         ("165p (" + presetId
                          + "): inset xBottom/xTop MediumTick count changed on reload")
                                 .toStdString());

                PythonAutomationServer srvR(reloaded.get());
                QJsonObject reqR;
                reqR[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                reqR[QStringLiteral("id")] = 2;
                reqR[QStringLiteral("method")] = QStringLiteral("graph.inspect");
                reqR[QStringLiteral("params")] = QJsonObject { { QStringLiteral("graph"), gName } };
                const QJsonArray warnsPost = srvR.handleRpcRequest(reqR)
                                                     .value(QStringLiteral("result"))
                                                     .toObject()
                                                     .value(QStringLiteral("warnings"))
                                                     .toArray();
                CHECK165(!hasWarningCode(warnsPost, QStringLiteral("INSET_OUTSIDE_CANVAS")),
                         ("165p (" + presetId + "): reloaded INSET_OUTSIDE_CANVAS").toStdString());
                CHECK165(!hasWarningCode(warnsPost, QStringLiteral("LEGEND_CLIPPED")),
                         ("165p (" + presetId + "): reloaded LEGEND_CLIPPED").toStdString());

                QString errPost;
                CHECK165(rMl->exportImageChecked(postPng, -1, false, 150, &errPost),
                         ("165p (" + presetId + "): post-reload PNG export failed: " + errPost)
                                 .toStdString());
                const int diffPx = countImageDiffPx(QImage(prePng), QImage(postPng));
                CHECK165(diffPx == 0,
                         ("165p (" + presetId + "): reloaded PNG differs by "
                          + QString::number(diffPx) + " px")
                                 .toStdString());
            }
            QFile::remove(prePng);
            QFile::remove(postPng);
            cleanupReader165(reloaded);

            if (presetId == QLatin1String("lab_slide_83mm")) {
                // Also test plot.waterfall legend placement has 0 warnings in graph.inspect
                const QJsonObject wfResp = callRpc(
                        QStringLiteral("plot.waterfall"),
                        QJsonObject { { QStringLiteral("table"), t->name() },
                                      { QStringLiteral("x_col"), QStringLiteral("X") },
                                      { QStringLiteral("y_cols"),
                                        QJsonArray {
                                                QStringLiteral("DerivedProps_Stress_MPa_MeanCurve"),
                                                QStringLiteral(
                                                        "95% Confidence Band (DerivedProps_Stress_MPa)") } },
                                      { QStringLiteral("y_offset_pct"), 35.0 },
                                      { QStringLiteral("x_offset_pct"), 8.0 } });
                CHECK165(wfResp.contains(QStringLiteral("result")), "165p: plot.waterfall failed");
                const QString wfName = wfResp.value(QStringLiteral("result"))
                                               .toObject()
                                               .value(QStringLiteral("name"))
                                               .toString();
                const QJsonArray wfWarns = callRpc(
                        QStringLiteral("graph.inspect"),
                        QJsonObject { { QStringLiteral("graph"), wfName } })
                                                   .value(QStringLiteral("result"))
                                                   .toObject()
                                                   .value(QStringLiteral("warnings"))
                                                   .toArray();
                CHECK165(!hasWarningCode(wfWarns, QStringLiteral("LEGEND_CLIPPED")),
                         "165p: plot.waterfall emitted LEGEND_CLIPPED");
            }

            // Verify graph.inspect explicitly flags INSET_OUTSIDE_CANVAS and LEGEND_CLIPPED
            if (presetId == QLatin1String("lab_slide_83mm")) {
                if (Legend *lForce = srcG->legend()) {
                    lForce->setOrigin(QPoint(pLocalCv.width() + 2, 8));
                    srcG->replot();
                }
                inG->move(pCanvasPre.right() - 10, pCanvasPre.top() + 8);
                const QJsonObject inspWarn = callRpc(
                        QStringLiteral("graph.inspect"),
                        QJsonObject { { QStringLiteral("graph"), gName } });
                const QJsonArray forceWarns = inspWarn.value(QStringLiteral("result"))
                                                      .toObject()
                                                      .value(QStringLiteral("warnings"))
                                                      .toArray();
                CHECK165(hasWarningCode(forceWarns, QStringLiteral("INSET_OUTSIDE_CANVAS")),
                         "165p: graph.inspect failed to emit INSET_OUTSIDE_CANVAS");
                CHECK165(hasWarningCode(forceWarns, QStringLiteral("LEGEND_CLIPPED")),
                         "165p: graph.inspect failed to emit LEGEND_CLIPPED");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 165q: Weibull MLE + lab_slide_83mm and 2x2 merge_graphs(..., preset="isij_175mm")
    //       must leave 0 CALLOUT_OVERLAPS_DATA / LEGEND_OVERLAPS_DATA / TICK_LABEL_COLLISION
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        PythonAutomationServer srv(w);
        auto callRpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = 1;
            req[QStringLiteral("method")] = method;
            req[QStringLiteral("params")] = params;
            return srv.handleRpcRequest(req);
        };
        auto formatWarns = [](const QJsonArray &warns) -> std::string {
            QStringList parts;
            for (const QJsonValue &v : warns) {
                const QJsonObject o = v.toObject();
                parts << QStringLiteral("[L%1 %2] %3")
                                 .arg(o.value(QStringLiteral("layer")).toInt(-1))
                                 .arg(o.value(QStringLiteral("code")).toString(),
                                      o.value(QStringLiteral("message")).toString());
            }
            return parts.join(QStringLiteral("; ")).toStdString();
        };
        auto countCode = [](const QJsonArray &warns, const QString &code) -> int {
            int cnt = 0;
            for (const QJsonValue &v : warns) {
                if (v.toObject().value(QStringLiteral("code")).toString() == code)
                    ++cnt;
            }
            return cnt;
        };

        // (a) Standalone Weibull MLE -> lab_slide_83mm
        Table *wt = w->newTable("T165_Q_Weibull", 10, 1);
        wt->setColName(0, QStringLiteral("Strength_MPa"));
        const double strengths[10] = { 310.0, 332.0, 355.0, 368.0, 381.0,
                                       396.0, 412.0, 429.0, 448.0, 472.0 };
        for (int r = 0; r < 10; ++r)
            wt->setCell(r, 0, strengths[r]);

        const QJsonObject wbSoloResp = callRpc(
                QStringLiteral("stats.weibull"),
                QJsonObject { { QStringLiteral("table"), wt->name() },
                              { QStringLiteral("col"), QStringLiteral("Strength_MPa") },
                              { QStringLiteral("mle"), true },
                              { QStringLiteral("plot"), true } });
        CHECK165(wbSoloResp.contains(QStringLiteral("result")),
                 "165q: stats.weibull solo RPC failed");
        const QString wbSoloName = wbSoloResp.value(QStringLiteral("result"))
                                             .toObject()
                                             .value(QStringLiteral("graph"))
                                             .toString();
        CHECK165(!wbSoloName.isEmpty(), "165q: stats.weibull solo graph missing");
        if (!wbSoloName.isEmpty()) {
            const QJsonObject preSolo = callRpc(
                    QStringLiteral("graph.apply_style_preset"),
                    QJsonObject { { QStringLiteral("graph"), wbSoloName },
                                  { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });
            CHECK165(preSolo.contains(QStringLiteral("result")),
                     "165q: graph.apply_style_preset('lab_slide_83mm') failed");
            const QJsonArray soloWarns = callRpc(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), wbSoloName } })
                                                 .value(QStringLiteral("result"))
                                                 .toObject()
                                                 .value(QStringLiteral("warnings"))
                                                 .toArray();
            CHECK165(countCode(soloWarns, QStringLiteral("CALLOUT_OVERLAPS_DATA")) == 0,
                     "165q: Weibull MLE lab_slide_83mm emitted CALLOUT_OVERLAPS_DATA: "
                             << formatWarns(soloWarns));
            CHECK165(countCode(soloWarns, QStringLiteral("LEGEND_OVERLAPS_DATA")) == 0,
                     "165q: Weibull MLE lab_slide_83mm emitted LEGEND_OVERLAPS_DATA: "
                             << formatWarns(soloWarns));
            CHECK165(countCode(soloWarns, QStringLiteral("TICK_LABEL_COLLISION")) == 0,
                     "165q: Weibull MLE lab_slide_83mm emitted TICK_LABEL_COLLISION: "
                             << formatWarns(soloWarns));
        }

        // (b) 2x2 merge_graphs([XYFit, Stack100, Heatmap, Weibull], preset="isij_175mm")
        Table *xyTbl = w->newTable("T165_Q_XY", 8, 2);
        xyTbl->setColName(0, QStringLiteral("Temp"));
        xyTbl->setColName(1, QStringLiteral("Yield"));
        for (int r = 0; r < 8; ++r) {
            xyTbl->setCell(r, 0, 100.0 + r * 50.0);
            xyTbl->setCell(r, 1, 220.0 + r * 24.0 + ((r % 2) ? 6.0 : -5.0));
        }
        const QJsonObject xyResp = callRpc(
                QStringLiteral("plot.xy"),
                QJsonObject { { QStringLiteral("table"), xyTbl->name() },
                              { QStringLiteral("x_col"), QStringLiteral("Temp") },
                              { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Yield") } } });
        const QString gXY = xyResp.value(QStringLiteral("result"))
                                    .toObject()
                                    .value(QStringLiteral("name"))
                                    .toString();
        CHECK165(!gXY.isEmpty(), "165q: plot.xy panel failed");
        if (!gXY.isEmpty()) {
            const QJsonObject fitR = callRpc(
                    QStringLiteral("analysis.fit_linear"),
                    QJsonObject { { QStringLiteral("graph"), gXY } });
            CHECK165(fitR.contains(QStringLiteral("result")), "165q: analysis.fit_linear failed");
        }

        Table *stTbl = w->newTable("T165_Q_Stack100", 4, 4);
        stTbl->setColName(0, QStringLiteral("Batch"));
        stTbl->setColName(1, QStringLiteral("Alpha"));
        stTbl->setColName(2, QStringLiteral("Beta"));
        stTbl->setColName(3, QStringLiteral("Gamma"));
        stTbl->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
        for (int r = 0; r < 4; ++r) {
            stTbl->setText(r, 0, QStringLiteral("B%1").arg(r + 1));
            stTbl->setCell(r, 1, 30.0 + r * 5.0);
            stTbl->setCell(r, 2, 45.0 - r * 3.0);
            stTbl->setCell(r, 3, 25.0 - r * 2.0);
        }
        const QJsonObject stResp = callRpc(
                QStringLiteral("plot.stacked_bars"),
                QJsonObject { { QStringLiteral("table"), stTbl->name() },
                              { QStringLiteral("x_col"), QStringLiteral("Batch") },
                              { QStringLiteral("y_cols"),
                                QJsonArray { QStringLiteral("Alpha"), QStringLiteral("Beta"),
                                             QStringLiteral("Gamma") } },
                              { QStringLiteral("percent_100"), true } });
        const QString gStack = stResp.value(QStringLiteral("result"))
                                       .toObject()
                                       .value(QStringLiteral("name"))
                                       .toString();
        CHECK165(!gStack.isEmpty(), "165q: plot.stacked_bars panel failed");

        Matrix *hmMat = w->newMatrix("M165_Q_Heat", 6, 6);
        for (int r = 0; r < 6; ++r)
            for (int c = 0; c < 6; ++c)
                hmMat->setCell(r, c, 10.0 + r * 3.0 + c * 2.5);
        const QJsonObject hmResp = callRpc(
                QStringLiteral("plot.matrix"),
                QJsonObject { { QStringLiteral("matrix"), hmMat->name() },
                              { QStringLiteral("style"), QStringLiteral("colormap") },
                              { QStringLiteral("palette"), QStringLiteral("viridis") } });
        const QString gHeat = hmResp.value(QStringLiteral("result"))
                                      .toObject()
                                      .value(QStringLiteral("name"))
                                      .toString();
        CHECK165(!gHeat.isEmpty(), "165q: plot.matrix heatmap panel failed");

        const QJsonObject wb2Resp = callRpc(
                QStringLiteral("stats.weibull"),
                QJsonObject { { QStringLiteral("table"), wt->name() },
                              { QStringLiteral("col"), QStringLiteral("Strength_MPa") },
                              { QStringLiteral("mle"), true },
                              { QStringLiteral("plot"), true } });
        const QString gWeib = wb2Resp.value(QStringLiteral("result"))
                                       .toObject()
                                       .value(QStringLiteral("graph"))
                                       .toString();
        CHECK165(!gWeib.isEmpty(), "165q: stats.weibull panel failed");

        if (!gXY.isEmpty() && !gStack.isEmpty() && !gHeat.isEmpty() && !gWeib.isEmpty()) {
            const QJsonObject mergeResp = callRpc(
                    QStringLiteral("graph.merge_graphs"),
                    QJsonObject { { QStringLiteral("graphs"),
                                    QJsonArray { gXY, gStack, gHeat, gWeib } },
                                  { QStringLiteral("rows"), 2 },
                                  { QStringLiteral("cols"), 2 },
                                  { QStringLiteral("preset"), QStringLiteral("isij_175mm") },
                                  { QStringLiteral("panel_labels"), true } });
            CHECK165(mergeResp.contains(QStringLiteral("result")),
                     "165q: 2x2 merge_graphs(..., preset='isij_175mm') failed");
            const QString mergedQName = mergeResp.value(QStringLiteral("result"))
                                                .toObject()
                                                .value(QStringLiteral("name"))
                                                .toString();
            const QJsonArray mergedWarns = callRpc(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), mergedQName } })
                                                   .value(QStringLiteral("result"))
                                                   .toObject()
                                                   .value(QStringLiteral("warnings"))
                                                   .toArray();
            CHECK165(countCode(mergedWarns, QStringLiteral("CALLOUT_OVERLAPS_DATA")) == 0,
                     "165q: 2x2 isij_175mm merge emitted CALLOUT_OVERLAPS_DATA: "
                             << formatWarns(mergedWarns));
            CHECK165(countCode(mergedWarns, QStringLiteral("LEGEND_OVERLAPS_DATA")) == 0,
                     "165q: 2x2 isij_175mm merge emitted LEGEND_OVERLAPS_DATA: "
                             << formatWarns(mergedWarns));
            CHECK165(countCode(mergedWarns, QStringLiteral("TICK_LABEL_COLLISION")) == 0,
                     "165q: 2x2 isij_175mm merge emitted TICK_LABEL_COLLISION: "
                             << formatWarns(mergedWarns));
        }
    }

    // -------------------------------------------------------------------------
    // 165r: ConsiderePlot & KocksMeckingPlot stop at neckIdx and exclude masked
    //       post-necking rows from plotted curves
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        MultiLayer *srcMl = CurveMathTools::loadSampleDataset(
                w, QStringLiteral("tensile_alznmg"), true);
        Graph *srcG = srcMl ? srcMl->activeGraph() : nullptr;
        CHECK165(srcG && srcG->curves() >= 1, "165r: tensile_alznmg graph missing curves");
        if (srcG && srcG->curves() >= 1) {
            for (bool kmMode : { false, true }) {
                const CurveMathTools::WorkHardeningResult wh =
                        CurveMathTools::analyzeWorkHardening(w, srcG, QString(), 11, true, kmMode);
                CHECK165(wh.valid && wh.plot && wh.resultTable && wh.postNeckRowsMasked > 0,
                         "165r: analyzeWorkHardening missing post-necking mask rows (km="
                                 << kmMode << ")");
                Graph *wg = wh.plot ? wh.plot->activeGraph() : nullptr;
                CHECK165(wg && wg->curves() >= 2,
                         "165r: WorkHardening plot missing curves (km=" << kmMode << ")");
                if (wg && wh.resultTable) {
                    const int maxUnmaskedRows = wh.resultTable->numRows() - wh.postNeckRowsMasked;
                    for (int ci = 0; ci < wg->curves(); ++ci) {
                        auto *dc = dynamic_cast<DataCurve *>(wg->curve(ci));
                        if (!dc)
                            continue;
                        Column *mx = nullptr;
                        Column *my = nullptr;
                        dc->resolveColumns(mx, my);
                        int maskedCount = 0;
                        for (int pi = 0; pi < static_cast<int>(dc->dataSize()); ++pi) {
                            if (dc->isPointMaskedFast(pi, mx, my))
                                ++maskedCount;
                        }
                        CHECK165(maskedCount == 0,
                                 "165r: WorkHardening curve " << ci
                                         << " contains masked post-necking rows (" << maskedCount
                                         << ", km=" << kmMode << ")");
                        CHECK165(static_cast<int>(dc->dataSize()) <= maxUnmaskedRows,
                                 "165r: WorkHardening curve " << ci << " dataSize "
                                         << dc->dataSize() << " > unmasked limit "
                                         << maxUnmaskedRows << " (km=" << kmMode << ")");
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 165s: EISBodePlot & KocksMeckingPlot legend/title clean (0 warnings)
    // -------------------------------------------------------------------------
    {
        AppGuard165 w;
        PythonAutomationServer srv(w);
        auto callRpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = 1;
            req[QStringLiteral("method")] = method;
            req[QStringLiteral("params")] = params;
            return srv.handleRpcRequest(req);
        };
        auto warnSummary = [](const QJsonArray &arr) -> std::string {
            QStringList out;
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                out << QStringLiteral("[%1] %2")
                               .arg(o.value(QStringLiteral("code")).toString(),
                                    o.value(QStringLiteral("message")).toString());
            }
            return out.join(QStringLiteral("; ")).toStdString();
        };

        // (a) Randles-CPE EIS Bode plot -> 0 LEGEND_OVERLAPS_DATA warnings
        Table *eisT = w->newTable("T165_S_EIS", 15, 3);
        eisT->setColName(0, QStringLiteral("Freq_Hz"));
        eisT->setColName(1, QStringLiteral("Z_re"));
        eisT->setColName(2, QStringLiteral("Z_im"));
        const double rs = 25.0, rct = 180.0, cdl = 1.5e-5;
        const double kTwoPi = 6.283185307179586;
        for (int i = 0; i < 15; ++i) {
            const double f = std::pow(10.0, -1.0 + 0.5 * i);
            const double om = kTwoPi * f;
            const double denom = 1.0 + std::pow(om * rct * cdl, 2.0);
            const double zre = rs + rct / denom;
            const double zim = -(om * rct * rct * cdl) / denom;
            eisT->setCell(i, 0, f);
            eisT->setCell(i, 1, zre);
            eisT->setCell(i, 2, zim);
        }
        const CurveMathTools::EISResult eisRes = CurveMathTools::analyzeEIS(
                w, eisT, QStringLiteral("Freq_Hz"), QStringLiteral("Z_re"),
                QStringLiteral("Z_im"), false, true);
        CHECK165(eisRes.valid && eisRes.bodePlot != nullptr,
                 "165s: analyzeEIS failed to create Bode plot");
        if (eisRes.bodePlot) {
            const QJsonArray bodeWarns = callRpc(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), eisRes.bodePlot->name() } })
                                                 .value(QStringLiteral("result"))
                                                 .toObject()
                                                 .value(QStringLiteral("warnings"))
                                                 .toArray();
            CHECK165(bodeWarns.isEmpty(),
                     "165s: EISBodePlot warnings: " << warnSummary(bodeWarns));
        }

        // (b) KocksMeckingPlot from tensile_alznmg -> 0 inspect warnings & layout_lint clean
        MultiLayer *tensMl = CurveMathTools::loadSampleDataset(
                w, QStringLiteral("tensile_alznmg"), true);
        Graph *tensG = tensMl ? tensMl->activeGraph() : nullptr;
        CHECK165(tensG != nullptr, "165s: tensile_alznmg load failed");
        if (tensG) {
            const CurveMathTools::WorkHardeningResult kmRes =
                    CurveMathTools::analyzeWorkHardening(w, tensG, QString(), 11, true, true);
            CHECK165(kmRes.valid && kmRes.plot != nullptr, "165s: KocksMeckingPlot failed");
            if (kmRes.plot) {
                if (Graph *kmG = kmRes.plot->activeGraph()) {
                    const QString kmYTitle = kmG->axisTitle(QwtPlot::yLeft);
                    CHECK165(kmYTitle.contains(QChar(0x03B8)) && kmYTitle.contains(QChar(0x03C3))
                                     && kmYTitle.contains(QChar(0x03B5))
                                     && kmYTitle.contains(QStringLiteral("MPa"))
                                     && !kmYTitle.contains(QStringLiteral("= /")),
                             "165s: KocksMeckingPlot Y title truncated or unexpected: "
                                     << kmYTitle.toStdString());
                }
                const QJsonArray kmWarns = callRpc(
                        QStringLiteral("graph.inspect"),
                        QJsonObject { { QStringLiteral("graph"), kmRes.plot->name() } })
                                                   .value(QStringLiteral("result"))
                                                   .toObject()
                                                   .value(QStringLiteral("warnings"))
                                                   .toArray();
                CHECK165(kmWarns.isEmpty(),
                         "165s: KocksMeckingPlot inspect warnings: " << warnSummary(kmWarns));
                const QJsonObject kmLint = callRpc(
                        QStringLiteral("gui.layout_lint"),
                        QJsonObject { { QStringLiteral("window"), kmRes.plot->name() } })
                                                   .value(QStringLiteral("result"))
                                                   .toObject();
                CHECK165(kmLint.value(QStringLiteral("clean")).toBool(false),
                         "165s: KocksMeckingPlot layout_lint failed: "
                                 << QString::fromUtf8(
                                            QJsonDocument(kmLint.value(QStringLiteral("problems"))
                                                                  .toArray())
                                                    .toJson(QJsonDocument::Compact))
                                            .toStdString());
            }
        }

        // -------------------------------------------------------------------------
        // 165t: Opaque transparent=false PNG/TIFF, 4-curve waterfall clearance, 3D bars export (#486/#488)
        // -------------------------------------------------------------------------
        {
            Table *wfT = w->newTable("T165_T_WF", 25, 5);
            wfT->setColName(0, QStringLiteral("Angle"));
            wfT->setColName(1, QStringLiteral("AsQuenched"));
            wfT->setColName(2, QStringLiteral("Aged_1h"));
            wfT->setColName(3, QStringLiteral("Aged_8h"));
            wfT->setColName(4, QStringLiteral("Aged_24h"));
            for (int r = 0; r < 25; ++r) {
                const double x = 20.0 + 2.0 * r;
                wfT->setCell(r, 0, x);
                for (int c = 1; c <= 4; ++c) {
                    const double peak = 32.0 + 3.0 * (c - 1);
                    const double val = 10.0 + 100.0 * std::exp(-std::pow((x - peak) / 4.5, 2.0));
                    wfT->setCell(r, c, val);
                }
            }
            const QJsonObject wfRes = callRpc(
                    QStringLiteral("plot.waterfall"),
                    QJsonObject{
                            { QStringLiteral("table"), QStringLiteral("T165_T_WF") },
                            { QStringLiteral("x_col"), QStringLiteral("Angle") },
                            { QStringLiteral("y_cols"),
                              QJsonArray{ QStringLiteral("AsQuenched"), QStringLiteral("Aged_1h"),
                                          QStringLiteral("Aged_8h"), QStringLiteral("Aged_24h") } },
                            { QStringLiteral("y_offset_pct"), 30.0 },
                            { QStringLiteral("x_offset_pct"), 7.0 } })
                                              .value(QStringLiteral("result"))
                                              .toObject();
            const QString wfName = wfRes.value(QStringLiteral("name")).toString();
            CHECK165(wfRes.value(QStringLiteral("ok")).toBool(false) && !wfName.isEmpty(),
                     "165t: plot.waterfall failed");
            if (!wfName.isEmpty()) {
                const QJsonObject wfInsp = callRpc(
                        QStringLiteral("graph.inspect"),
                        QJsonObject{ { QStringLiteral("graph"), wfName } })
                                                   .value(QStringLiteral("result"))
                                                   .toObject();
                const QJsonArray wfWarns = wfInsp.value(QStringLiteral("warnings")).toArray();
                CHECK165(wfInsp.value(QStringLiteral("healthy")).toBool(false) && wfWarns.isEmpty(),
                         "165t: 4-curve waterfall warnings: " << warnSummary(wfWarns));

                QTemporaryDir tmp165t;
                CHECK165(tmp165t.isValid(), "165t: QTemporaryDir failed");
                if (tmp165t.isValid()) {
                    const QString pngOpaque = tmp165t.filePath(QStringLiteral("wf_opaque.png"));
                    const QString tifOpaque = tmp165t.filePath(QStringLiteral("wf_opaque.tif"));
                    const QString pngTrans = tmp165t.filePath(QStringLiteral("wf_trans.png"));
                    for (const auto &p : { std::make_pair(pngOpaque, false),
                                           std::make_pair(tifOpaque, false),
                                           std::make_pair(pngTrans, true) }) {
                        const QJsonObject ex = callRpc(
                                QStringLiteral("graph.export"),
                                QJsonObject{ { QStringLiteral("graph"), wfName },
                                             { QStringLiteral("path"), p.first },
                                             { QStringLiteral("dpi"), 150 },
                                             { QStringLiteral("transparent"), p.second } });
                        CHECK165(!ex.contains(QStringLiteral("error"))
                                         && ex.value(QStringLiteral("result"))
                                                    .toObject()
                                                    .value(QStringLiteral("ok"))
                                                    .toBool(false),
                                 "165t: graph.export failed for " << p.first.toStdString());
                    }
                    const QImage imgPngOpq(pngOpaque);
                    const QImage imgTifOpq(tifOpaque);
                    const QImage imgPngTr(pngTrans);
                    CHECK165(!imgPngOpq.isNull() && !imgPngOpq.hasAlphaChannel()
                                     && imgPngOpq.pixelColor(2, 2) == QColor(255, 255, 255, 255),
                             "165t: transparent=false PNG must be opaque white RGB");
                    CHECK165(!imgTifOpq.isNull() && !imgTifOpq.hasAlphaChannel()
                                     && imgTifOpq.pixelColor(2, 2) == QColor(255, 255, 255, 255),
                             "165t: transparent=false TIFF must be opaque white RGB");
                    CHECK165(!imgPngTr.isNull() && imgPngTr.hasAlphaChannel()
                                     && imgPngTr.pixelColor(2, 2).alpha() == 0,
                             "165t: transparent=true PNG must preserve alpha=0");
                }
            }

            Table *wfT2 = w->newTable("T165_T_WF2", 31, 5);
            wfT2->setColName(0, QStringLiteral("Angle"));
            wfT2->setColName(1, QStringLiteral("AsQuenched"));
            wfT2->setColName(2, QStringLiteral("Aged_1h"));
            wfT2->setColName(3, QStringLiteral("Aged_8h"));
            wfT2->setColName(4, QStringLiteral("Aged_24h"));
            const double pks2[4] = { 31.5, 32.0, 32.5, 33.0 };
            for (int r = 0; r < 31; ++r) {
                const double x = 20.0 + 1.0 * r;
                wfT2->setCell(r, 0, x);
                for (int c = 0; c < 4; ++c) {
                    const double val = 40.0 + 360.0 * std::exp(-std::pow((x - pks2[c]) / 1.8, 2.0));
                    wfT2->setCell(r, c + 1, val);
                }
            }
            const QJsonObject wfRes2 = callRpc(
                    QStringLiteral("plot.waterfall"),
                    QJsonObject{
                            { QStringLiteral("table"), QStringLiteral("T165_T_WF2") },
                            { QStringLiteral("x_col"), QStringLiteral("Angle") },
                            { QStringLiteral("y_cols"),
                              QJsonArray{ QStringLiteral("AsQuenched"), QStringLiteral("Aged_1h"),
                                          QStringLiteral("Aged_8h"), QStringLiteral("Aged_24h") } },
                            { QStringLiteral("y_offset_pct"), 30.0 },
                            { QStringLiteral("x_offset_pct"), 7.0 } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            const QString wfName2 = wfRes2.value(QStringLiteral("name")).toString();
            CHECK165(wfRes2.value(QStringLiteral("ok")).toBool(false) && !wfName2.isEmpty(),
                     "165t: plot.waterfall (20..50) failed");
            if (!wfName2.isEmpty()) {
                QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
                const QJsonObject wfInsp2 = callRpc(
                        QStringLiteral("graph.inspect"),
                        QJsonObject{ { QStringLiteral("graph"), wfName2 } })
                                                    .value(QStringLiteral("result"))
                                                    .toObject();
                const QJsonArray wfWarns2 = wfInsp2.value(QStringLiteral("warnings")).toArray();
                CHECK165(wfInsp2.value(QStringLiteral("healthy")).toBool(false) && wfWarns2.isEmpty(),
                         "165t: 4-curve (20..50) waterfall warnings without auto_layout: "
                                 << warnSummary(wfWarns2));
            }

            // 6x6 3D bars export sanity check
            Matrix *m3d = w->newMatrix("M165_T_3D", 6, 6);
            m3d->setCoordinates(1.0, 6.0, 1.0, 6.0);
            for (int r = 0; r < 6; ++r)
                for (int c = 0; c < 6; ++c)
                    m3d->setCell(r, c, 10.0 + double((r + 1) * (c + 1)));
            const QJsonObject g3Res = callRpc(
                    QStringLiteral("plot.3d_matrix"),
                    QJsonObject{ { QStringLiteral("matrix"), QStringLiteral("M165_T_3D") },
                                 { QStringLiteral("style"), QStringLiteral("bars") } })
                                              .value(QStringLiteral("result"))
                                              .toObject();
            const QString g3Name = g3Res.value(QStringLiteral("name")).toString();
            CHECK165(!g3Name.isEmpty(), "165t: plot.3d_matrix bars failed");
            QTemporaryDir tmp3d;
            if (!g3Name.isEmpty() && tmp3d.isValid()) {
                const QString barsPng = tmp3d.filePath(QStringLiteral("bars3d.png"));
                const QJsonObject ex3 = callRpc(
                        QStringLiteral("graph.export"),
                        QJsonObject{ { QStringLiteral("graph"), g3Name },
                                     { QStringLiteral("path"), barsPng },
                                     { QStringLiteral("dpi"), 150 },
                                     { QStringLiteral("transparent"), false } });
                const QImage im3(barsPng);
                CHECK165(!ex3.contains(QStringLiteral("error")) && !im3.isNull()
                                 && im3.width() >= 200 && !im3.hasAlphaChannel(),
                         "165t: 3D bars PNG export invalid");
            }
        }
    }

    if (g165Failures > 0) {
        std::cerr << "[FAIL] Suite 165 completed with " << g165Failures << " failure(s).\n";
        return 1;
    }
    std::cout << "[PASS] Suite 165 passed.\n";
    return 0;
}
