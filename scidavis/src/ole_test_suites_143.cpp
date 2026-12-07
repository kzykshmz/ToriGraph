#include "ole_test_common.h"
#include "GraphInspectorDock.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 143: page and plot frame sizes as the user sees them
// (docs/ToriGraph_GUI使いやすさ監査_2026-12-07.md, 順位 6, 7, 8, 19, 20, 21)
//   143a Page Setup: "Fit Page to Layers" then OK keeps the fitted page (OK used to set the
//        size shown before the fit again)
//   143b an aspect ratio button keeps the frame width (60 x 60 mm -> 60 x 45 mm at 4:3, not
//        69.3 x 52 mm)
//   143c with the aspect ratio locked, the inspector's frame height follows the width typed
//   143d px in the inspector's unit box only shows a page in mm in pixels; the page stays mm,
//        and a size typed in px is set in mm
//   143e a frame the page draws smaller says "set ... drawn ..." in the inspector and the pill
//   143f a preset named for 85 mm that widens the page for an outside legend says so
//   143g Plot Details and the Arrange Layers dialog show the frame / layer in mm at 100 % on a
//        page in mm, and in px (with the unit) on a pixel page
// =============================================================================

namespace {

int g143Failures = 0;

#define CHECK143(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 143: " << msg << " (line " << __LINE__ << ")" << std::endl;       \
            ++g143Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard143
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard143()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard143()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump143(int ms = 80)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

MultiLayer *graph143(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 6, 2);
    if (!t)
        return nullptr;
    for (int r = 0; r < 6; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r * r);
    }
    return w->multilayerPlot(t, QStringList() << name + QStringLiteral("_2"), Graph::LineSymbols);
}

std::string mm143(const QSizeF &s)
{
    return QStringLiteral("%1x%2").arg(s.width(), 0, 'f', 2).arg(s.height(), 0, 'f', 2).toStdString();
}

bool near143(double a, double b, double tol)
{
    return std::fabs(a - b) <= tol;
}

QPushButton *buttonWithText143(QWidget *root, const char *context, const char *text)
{
    if (!root)
        return nullptr;
    const QString tr = QCoreApplication::translate(context, text);
    const QString en = QString::fromLatin1(text);
    for (QPushButton *b : root->findChildren<QPushButton *>()) {
        const QString bt = b->text();
        if (bt == tr || bt == en)
            return b;
    }
    return nullptr;
}

//! The number shown by a spin box, without its suffix.
double shownNumber143(QAbstractSpinBox *sb)
{
    QString t = sb->text();
    if (auto *s = qobject_cast<QSpinBox *>(sb))
        t.remove(s->suffix());
    bool ok = false;
    double v = QLocale().toDouble(t.trimmed(), &ok);
    if (!ok)
        v = t.trimmed().toDouble(&ok);
    return ok ? v : -1.0;
}

void closeGraph143(MultiLayer *ml)
{
    if (!ml)
        return;
    ml->askOnCloseEvent(false);
    ml->close();
    pump143(30);
}

} // namespace

int runSuite143PageAndFrameSizes(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 143: page and plot frame sizes...\n";
    g143Failures = 0;
    NonInteractiveGuard143 guard;
    const QString prevPreset = MultiLayer::newGraphStylePresetId();
    MultiLayer::setNewGraphStylePresetId(QString());

    auto *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmCloseTable = false;
    w->confirmClosePlot2D = false;
    w->confirmCloseFolder = false;
    w->resize(1280, 860);
    w->show();
    pump143();

    // ---- 143a: Page Setup, Fit Page to Layers, OK ------------------------------------------
    {
        MultiLayer *ml = graph143(w, QStringLiteral("Fit143"));
        CHECK143(ml && ml->activeGraph(), "143a: graph missing");
        if (ml && ml->activeGraph()) {
            w->activateSubWindow(ml);
            ml->setPageSizePhysical(150.0, 150.0, MultiLayer::UnitMm, 300);
            ml->setFrameSizeMm(QSizeF(40.0, 40.0));
            pump143();
            double fittedW = -1.0, fittedH = -1.0;
            bool sawDialog = false;
            QTimer::singleShot(0, qApp, [&]() {
                auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dlg)
                    return;
                sawDialog = true;
                QPushButton *fit = buttonWithText143(dlg, "MultiLayer", "Fit Page to Layers");
                QPushButton *ok = buttonWithText143(dlg, "MultiLayer", "&OK");
                if (fit) {
                    fit->click();
                    fittedW = ml->pageWidthPhysical();
                    fittedH = ml->pageHeightPhysical();
                }
                if (ok)
                    ok->click();
                else
                    dlg->reject();
            });
            ml->showPageSetupDialog();
            pump143();
            CHECK143(sawDialog && fittedW > 0.0, "143a: Page Setup or its fit button not found");
            if (fittedW > 0.0) {
                CHECK143(fittedW < 140.0, "143a: test premise: the fit did not shrink the page ("
                                                  << fittedW << " mm)");
                CHECK143(near143(ml->pageWidthPhysical(), fittedW, 0.02)
                                 && near143(ml->pageHeightPhysical(), fittedH, 0.02),
                         "143a: OK after the fit set the page to "
                                 << ml->pageWidthPhysical() << " x " << ml->pageHeightPhysical()
                                 << " mm instead of the fitted " << fittedW << " x " << fittedH);
                CHECK143(ml->pageUnit() == MultiLayer::UnitMm, "143a: the page unit changed");
            }
        }
        closeGraph143(ml);
    }

    // ---- 143b / 143c: aspect ratio buttons and the locked frame boxes -----------------------
    {
        MultiLayer *ml = graph143(w, QStringLiteral("Aspect143"));
        CHECK143(ml && ml->activeGraph(), "143b: graph missing");
        GraphInspectorDock *dock = w->graphInspectorDock();
        if (ml && ml->activeGraph()) {
            w->activateSubWindow(ml);
            ml->setPageSizePhysical(150.0, 150.0, MultiLayer::UnitMm, 300);
            ml->setFrameSizeMm(QSizeF(60.0, 60.0));
            pump143();
            ml->applyAspectRatioPreset(4.0 / 3.0, true);
            pump143();
            const QSizeF f43 = ml->frameSizeMm();
            CHECK143(near143(f43.width(), 60.0, 0.06) && near143(f43.height(), 45.0, 0.06),
                     "143b: 4:3 on a 60 x 60 mm frame gave " << mm143(f43)
                                                              << " (expected 60 x 45 mm)");
            ml->applyAspectRatioPreset(16.0 / 9.0, true);
            pump143();
            const QSizeF f169 = ml->frameSizeMm();
            CHECK143(near143(f169.width(), 60.0, 0.06) && near143(f169.height(), 33.8, 0.06),
                     "143b: 16:9 gave " << mm143(f169) << " (expected 60 x 33.8 mm)");
            ml->applyAspectRatioPreset(4.0 / 3.0, true);
            pump143();

            CHECK143(dock, "143c: inspector missing");
            if (dock) {
                dock->setTargetMultiLayer(ml, true);
                dock->setCollapsedRail(false);
                dock->show();
                dock->refreshAll();
                pump143();
                auto *fw = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorFrameWidthMm"));
                auto *fh = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorFrameHeightMm"));
                CHECK143(fw && fh, "143c: frame size boxes missing");
                if (fw && fh) {
                    CHECK143(ml->keepAspectRatio(), "143c: test premise: ratio not locked");
                    const int undo0 = ml->undoStack()->count();
                    fw->setValue(80.0);
                    pump143();
                    const QSizeF f = ml->frameSizeMm();
                    CHECK143(near143(f.width(), 80.0, 0.06) && near143(f.height(), 60.0, 0.06),
                             "143c: typing 80 mm with the ratio locked gave " << mm143(f)
                                                                             << " (expected 80 x 60)");
                    CHECK143(near143(fh->value(), 60.0, 0.06),
                             "143c: the height box shows " << fh->value());
                    CHECK143(near143(ml->targetAspectRatio(), 4.0 / 3.0, 0.01),
                             "143c: the locked ratio became " << ml->targetAspectRatio());
                    CHECK143(ml->undoStack()->count() == undo0 + 1,
                             "143c: one typed size must be one Undo step");
                    fh->setValue(30.0);
                    pump143();
                    CHECK143(near143(ml->frameSizeMm().width(), 40.0, 0.06),
                             "143c: the width did not follow the height: "
                                     << mm143(ml->frameSizeMm()));
                    // Unlocked, the boxes are independent again.
                    ml->setKeepAspectRatio(false);
                    dock->refreshAll();
                    pump143();
                    fw->setValue(50.0);
                    pump143();
                    CHECK143(near143(ml->frameSizeMm().width(), 50.0, 0.06)
                                     && near143(ml->frameSizeMm().height(), 30.0, 0.06),
                             "143c: unlocked width changed the height: "
                                     << mm143(ml->frameSizeMm()));
                }
            }
        }
        closeGraph143(ml);
    }

    // ---- 143d: px in the inspector's unit box ----------------------------------------------
    {
        MultiLayer *ml = graph143(w, QStringLiteral("Unit143"));
        GraphInspectorDock *dock = w->graphInspectorDock();
        CHECK143(ml && dock, "143d: graph or inspector missing");
        if (ml && dock) {
            w->activateSubWindow(ml);
            ml->setPageSizePhysical(100.0, 80.0, MultiLayer::UnitMm, 300);
            dock->setTargetMultiLayer(ml, true);
            dock->refreshAll();
            pump143();
            auto *unit = dock->findChild<QComboBox *>(QStringLiteral("inspectorPageUnitCombo"));
            auto *pw = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorPageWidth"));
            CHECK143(unit && pw, "143d: unit box or page width box missing");
            if (unit && pw) {
                const int undo0 = ml->undoStack()->count();
                unit->setCurrentIndex(unit->findData(int(MultiLayer::UnitPx)));
                pump143();
                CHECK143(ml->pageUnit() == MultiLayer::UnitMm,
                         "143d: choosing px turned the page into a pixel page");
                CHECK143(near143(ml->pageWidthPhysical(), 100.0, 0.01),
                         "143d: choosing px changed the page width to " << ml->pageWidthPhysical());
                CHECK143(ml->undoStack()->count() == undo0,
                         "143d: only viewing in px must not add an Undo step");
                CHECK143(near143(pw->value(), 100.0 / 25.4 * 96.0, 1.0)
                                 && pw->suffix().contains(QLatin1String("px")),
                         "143d: the width box shows " << pw->value() << pw->suffix().toStdString());
                dock->refreshAll();
                pump143();
                CHECK143(unit->currentData().toInt() == int(MultiLayer::UnitPx),
                         "143d: a refresh switched the shown unit back");
                pw->setValue(480.0);
                pump143();
                CHECK143(ml->pageUnit() == MultiLayer::UnitMm
                                 && near143(ml->pageWidthPhysical(), 480.0 / 96.0 * 25.4, 0.05),
                         "143d: 480 px typed gave a page of " << ml->pageWidthPhysical()
                                                              << " unit " << int(ml->pageUnit()));
                unit->setCurrentIndex(unit->findData(int(MultiLayer::UnitMm)));
                pump143();
                CHECK143(ml->pageUnit() == MultiLayer::UnitMm
                                 && near143(pw->value(), 127.0, 0.06),
                         "143d: back to mm the box shows " << pw->value());
            }
        }
        closeGraph143(ml);
    }

    // ---- 143e: a frame drawn smaller than its size -----------------------------------------
    {
        MultiLayer *ml = graph143(w, QStringLiteral("Clamp143"));
        GraphInspectorDock *dock = w->graphInspectorDock();
        CHECK143(ml && dock, "143e: graph or inspector missing");
        if (ml && dock) {
            w->activateSubWindow(ml);
            ml->setPageSizePhysical(140.0, 140.0, MultiLayer::UnitMm, 300);
            ml->setFrameSizeMm(QSizeF(60.0, 60.0));
            pump143();
            CHECK143(!ml->frameSizeClampedByPage() && ml->frameSizeClampText().isEmpty(),
                     "143e: a frame drawn at its size must not report a difference");
            ml->setPageSizePhysical(60.0, 60.0, MultiLayer::UnitMm, 300);
            pump143();
            const QString clamp = ml->frameSizeClampText();
            const QSizeF drawn = ml->measuredFrameSizeMm();
            std::cout << "[INFO] 143e clamp text: " << clamp.toStdString() << "\n";
            CHECK143(ml->frameSizeClampedByPage() && drawn.width() < 59.0,
                     "143e: test premise: the frame is not drawn smaller (" << mm143(drawn) << ")");
            CHECK143(clamp.contains(QLatin1String("60.0"))
                             && clamp.contains(QString::number(drawn.width(), 'f', 1)),
                     "143e: the text does not give both sizes: " << clamp.toStdString());
            QToolButton *pill = ml->canvasStatusPill();
            CHECK143(pill
                             && pill->property("_fullStatusText").toString().contains(clamp)
                             && pill->toolTip().contains(clamp),
                     "143e: the status pill does not say the frame is drawn smaller");
            dock->setTargetMultiLayer(ml, true);
            dock->refreshAll();
            pump143();
            auto *note = dock->findChild<QLabel *>(QStringLiteral("InspectorFrameSizeNote"));
            CHECK143(note && note->text().contains(clamp),
                     "143e: the inspector note does not give the drawn size: "
                             << (note ? note->text().toStdString() : std::string("(none)")));
            ml->setPageSizePhysical(140.0, 140.0, MultiLayer::UnitMm, 300);
            pump143();
            CHECK143(pill && !pill->property("_fullStatusText").toString().contains(clamp),
                     "143e: the pill still reports a smaller frame after enlarging the page");
        }
        closeGraph143(ml);
    }

    // ---- 143f: an 85 mm preset that widens the page says so --------------------------------
    {
        MultiLayer *ml = graph143(w, QStringLiteral("Preset143"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK143(g, "143f: graph missing");
        if (ml && g) {
            w->activateSubWindow(ml);
            pump143();
            g->placeLegendAnchor(Graph::LegendOutsideRight);
            pump143();
            CHECK143(g->plotWidget()->property("_outsideRightMargin").toInt() > 0,
                     "143f: test premise: the legend is not outside the frame");
            CHECK143(ml->applyStylePresetById(QStringLiteral("isij_85mm")), "143f: apply preset");
            pump143();
            const QString warn = ml->lastStylePresetWarnings().join(QLatin1Char(' '));
            std::cout << "[INFO] 143f page " << ml->pageWidthPhysical() << " mm, warnings: "
                      << warn.toStdString() << "\n";
            if (!near143(ml->pageWidthPhysical(), 85.0, 0.05)) {
                const QString wStr = QString::number(ml->pageWidthPhysical(), 'g', 4);
                CHECK143(warn.contains(wStr) && warn.contains(QLatin1String("85")),
                         "143f: the page became " << ml->pageWidthPhysical()
                                                  << " mm wide without a word: "
                                                  << warn.toStdString());
            }
        }
        closeGraph143(ml);
    }

    // ---- 143g: Plot Details and Arrange Layers in mm / px ----------------------------------
    {
        MultiLayer *ml = graph143(w, QStringLiteral("Dlg143"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK143(g, "143g: graph missing");
        if (ml && g) {
            w->activateSubWindow(ml);
            ml->setPageSizePhysical(120.0, 120.0, MultiLayer::UnitMm, 300);
            ml->setFrameSizeMm(QSizeF(60.0, 60.0));
            ml->setPageZoom(1.6);
            pump143();
            const QSizeF frameMm = ml->measuredFrameSizeMm();

            QPointer<PlotDialog> pd = new PlotDialog(true, w);
            pd->setAttribute(Qt::WA_DeleteOnClose);
            pd->setMultiLayer(ml);
            pd->show();
            pump143();
            auto *bw = pd->findChild<QSpinBox *>(QStringLiteral("PlotDialogLayerFrameWidth"));
            auto *bx = pd->findChild<QSpinBox *>(QStringLiteral("PlotDialogLayerFrameX"));
            CHECK143(bw && bx, "143g: Plot Details frame boxes missing");
            if (bw && bx) {
                std::cout << "[INFO] 143g Plot Details width shows '" << bw->text().toStdString()
                          << "', frame " << mm143(frameMm) << "\n";
                CHECK143(bw->suffix().contains(QLatin1String("mm"))
                                 && bx->suffix().contains(QLatin1String("mm")),
                         "143g: Plot Details shows no mm on a page in mm: '"
                                 << bw->text().toStdString() << "'");
                CHECK143(near143(shownNumber143(bw), frameMm.width(), 0.2),
                         "143g: Plot Details width " << bw->text().toStdString()
                                                     << " is not the frame at 100 % ("
                                                     << frameMm.width() << " mm)");
                // Typing mm: the frame becomes that size at 100 %.
                QSpinBox *bh = pd->findChild<QSpinBox *>(QStringLiteral("PlotDialogLayerFrameHeight"));
                QCheckBox *keep = pd->findChild<QCheckBox *>(QStringLiteral("PlotDialogLayerKeepAspect"));
                if (keep)
                    keep->setChecked(false);
                bw->findChild<QLineEdit *>()->setText(QStringLiteral("50"));
                bw->interpretText();
                if (bh) {
                    bh->findChild<QLineEdit *>()->setText(QStringLiteral("40"));
                    bh->interpretText();
                }
                bool ok = false;
                QMetaObject::invokeMethod(pd, "acceptParams", Qt::DirectConnection,
                                          Q_RETURN_ARG(bool, ok));
                pump143();
                const QSizeF after = ml->measuredFrameSizeMm();
                CHECK143(ok && near143(after.width(), 50.0, 0.4) && near143(after.height(), 40.0, 0.4),
                         "143g: 50 x 40 mm typed in Plot Details gave a frame of " << mm143(after));
            }
            if (pd)
                pd->close();
            pump143();

            LayerDialog *ld = new LayerDialog(w);
            ld->setAttribute(Qt::WA_DeleteOnClose);
            ld->setMultiLayer(ml);
            pump143();
            auto *lw = ld->findChild<QSpinBox *>(QStringLiteral("LayerDialogLayerGeoW"));
            CHECK143(lw, "143g: Arrange Layers geometry box missing");
            if (lw) {
                const double expMm = g->geometry().width() / ml->pageZoom() / MultiLayer::screenPxPerMm();
                std::cout << "[INFO] 143g Arrange Layers layer width shows '"
                          << lw->text().toStdString() << "' (" << expMm << " mm)\n";
                CHECK143(lw->suffix().contains(QLatin1String("mm"))
                                 && near143(shownNumber143(lw), expMm, 0.2),
                         "143g: Arrange Layers layer width shows '" << lw->text().toStdString()
                                                                    << "', expected " << expMm
                                                                    << " mm");
            }
            ld->close();
            pump143();

            // A pixel page keeps pixels, with the unit shown.
            ml->setPageZoom(1.0);
            ml->setPageSizePhysical(600.0, 500.0, MultiLayer::UnitPx, 300);
            pump143();
            QPointer<PlotDialog> pd2 = new PlotDialog(true, w);
            pd2->setAttribute(Qt::WA_DeleteOnClose);
            pd2->setMultiLayer(ml);
            pump143();
            auto *bw2 = pd2->findChild<QSpinBox *>(QStringLiteral("PlotDialogLayerFrameWidth"));
            CHECK143(bw2 && bw2->suffix().contains(QLatin1String("px"))
                             && bw2->value() == MultiLayer::layerFrameRect(ml->activeGraph()).width(),
                     "143g: a pixel page must show the frame in px: '"
                             << (bw2 ? bw2->text().toStdString() : std::string("(none)")) << "'");
            if (pd2)
                pd2->close();
            pump143();
        }
        closeGraph143(ml);
    }

    MultiLayer::setNewGraphStylePresetId(prevPreset);
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    pump143();

    if (g143Failures == 0)
        std::cout << "[PASS] Suite 143 page and plot frame sizes passed" << std::endl;
    return g143Failures == 0 ? 0 : 1;
}
