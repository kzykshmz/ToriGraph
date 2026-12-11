#include "ole_test_common.h"

#include "CurveStyleOps.h"

#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFontInfo>
#include <QMdiSubWindow>
#include <QPointer>
#include <QToolButton>

#include <iostream>

// =============================================================================
// Suite 145: widths and sizes found in the second review (2026-12-07)
//   145a the graph inspector asks for 320 px (its pages alone ask for about 250 px, so the main
//        window laid it out that narrow and cut typeface names and scope texts off)
//   145b the curve mini toolbar of a graph tiled beside a worksheet (520 px wide) goes into two
//        rows and stays within the graph window instead of spreading over the worksheet
//   145c in a wide graph window the same toolbar keeps one row
//   145d a page in mm viewed in px keeps its height exactly when the width is typed
//   145e a kept aspect ratio does not drift with frame edits
//   145f a new series colour keeps an opaque hatched fill
//   145g a graph plotted from a worksheet goes beside it (narrower if need be), not over it
// =============================================================================
namespace {

int g145Failures = 0;

#define CHECK145(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g145Failures;                                                                        \
        }                                                                                          \
    } while (0)

void pump145(int n = 8)
{
    for (int i = 0; i < n; ++i)
        QApplication::processEvents();
}

//! Shows the curve mini toolbar of \a g at once (no popup delay); returns it.
GraphMiniToolbar *popupCurveBar145(Graph *g)
{
    GraphMiniToolbar *bar = GraphMiniToolbar::instance();
    if (!bar || !g || !g->plotWidget())
        return bar;
    bar->popupForCurve(g, 0, g->plotWidget()->canvas()->mapToGlobal(QPoint(40, 40)));
    QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
    pump145();
    return bar;
}

//! Top of the curve name and of the Details... button: equal in one row.
QPair<int, int> nameAndLastRowTop145(GraphMiniToolbar *bar)
{
    int nameTop = -1;
    int lastTop = -1;
    if (QWidget *name = bar->findChild<QWidget *>(QStringLiteral("MiniCurveName")))
        nameTop = name->geometry().top();
    for (QToolButton *b : bar->findChildren<QToolButton *>()) {
        if (!b->isHidden() && b->parentWidget() == bar)
            lastTop = std::max(lastTop, b->geometry().top());
    }
    return qMakePair(nameTop, lastTop);
}

} // namespace

int runSuite145ReviewWidths(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 145: inspector and mini toolbar widths...\n";
    g145Failures = 0;
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    const bool prevQuit = QApplication::quitOnLastWindowClosed();
    const bool prevMini = GraphMiniToolbar::isMiniToolbarEnabled();
    QApplication::setQuitOnLastWindowClosed(false);
    qApp->setProperty("torigraph_noninteractive", true);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1600, 900);
    window->show();
    pump145();

    // Three curves, as in the sample graphs: the bar then also has the previous / next buttons.
    Table *t = window->newTable(QStringLiteral("Wrap145"), 6, 4);
    MultiLayer *ml = nullptr;
    if (t) {
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, r * 1.0);
            t->setCell(r, 1, r * r * 1.0);
            t->setCell(r, 2, r * 2.0);
            t->setCell(r, 3, 10.0 - r);
        }
        ml = window->multilayerPlot(t,
                                    QStringList() << QStringLiteral("Wrap145_2")
                                                  << QStringLiteral("Wrap145_3")
                                                  << QStringLiteral("Wrap145_4"),
                                    Graph::LineSymbols);
    }
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK145(g != nullptr, "145: no graph");
    GraphInspectorDock *dock = window->graphInspectorDock();
    if (ml && g) {
        window->activateSubWindow(ml);
        ml->show();
        if (dock) {
            dock->setTargetMultiLayer(ml, true);
            dock->show();
        }
        pump145(40);
    }

    // 145a
    if (dock) {
        if (!dock->isCollapsedRail()) {
            CHECK145(dock->sizeHint().width() >= 320,
                     "145a: the inspector asks for " << dock->sizeHint().width()
                                                     << " px, less than 320 px");
            if (dock->isVisible() && !dock->isFloating())
                CHECK145(dock->width() >= 318,
                         "145a: the inspector was shown " << dock->width() << " px wide");
        }
    } else {
        CHECK145(false, "145a: no graph inspector");
    }

    if (ml && g) {
        qApp->setProperty("torigraph_noninteractive", QVariant());
        GraphMiniToolbar::setMiniToolbarEnabled(true);

        // 145b: narrow graph window
        ml->resize(520, 480);
        pump145(20);
        GraphMiniToolbar *bar = popupCurveBar145(g);
        CHECK145(bar && !bar->isHidden(), "145b: the curve mini toolbar did not show");
        if (bar && !bar->isHidden()) {
            const int limit = std::max(ml->width() - 12, 360);
            CHECK145(bar->width() <= limit + 2,
                     "145b: the toolbar is " << bar->width() << " px wide in a " << ml->width()
                                             << " px graph window");
            if (bar->width() > limit + 2) {
                // Which widgets made it wide (the CI runner has other typefaces than a
                // Japanese PC): each shown child with its place and the width it asks for.
                std::cerr << "[DEBUG 145b] bar font '" << bar->font().family().toStdString()
                          << "' -> '" << QFontInfo(bar->font()).family().toStdString()
                          << "', margins " << bar->contentsMargins().left() << "+"
                          << bar->contentsMargins().right() << "\n";
                for (QWidget *cw : bar->findChildren<QWidget *>(QString(),
                                                                 Qt::FindDirectChildrenOnly)) {
                    if (cw->isHidden())
                        continue;
                    std::cerr << "[DEBUG 145b]   " << cw->metaObject()->className() << " '"
                              << cw->objectName().toStdString() << "' x " << cw->x() << " y "
                              << cw->y() << " w " << cw->width() << " hint "
                              << cw->sizeHint().width() << " min " << cw->minimumWidth()
                              << "\n";
                }
            }
            const auto tops = nameAndLastRowTop145(bar);
            CHECK145(tops.first >= 0 && tops.second > tops.first + 6,
                     "145b: the toolbar did not go into a second row (tops " << tops.first << ", "
                                                                           << tops.second << ")");
            bar->cancelScheduledAndHide();
        }

        // 145c: wide graph window
        ml->resize(1400, 700);
        pump145(20);
        bar = popupCurveBar145(g);
        if (bar && !bar->isHidden()) {
            const auto tops = nameAndLastRowTop145(bar);
            CHECK145(tops.first >= 0 && std::abs(tops.second - tops.first) <= 6,
                     "145c: a wide graph window still got two rows (tops " << tops.first << ", "
                                                                         << tops.second << ")");
            bar->cancelScheduledAndHide();
        } else {
            CHECK145(false, "145c: the curve mini toolbar did not show");
        }
        qApp->setProperty("torigraph_noninteractive", true);

        // 145d: a page in mm viewed in px: typing a width keeps the height exactly (the px
        // boxes show whole px; reading the untouched height back used to give 60.06 mm)
        if (dock) {
            ml->setPageSizePhysical(80.0, 60.0, MultiLayer::UnitMm, 300);
            dock->setTargetMultiLayer(ml, true);
            dock->refreshAll();
            pump145();
            auto *unit = dock->findChild<QComboBox *>(QStringLiteral("inspectorPageUnitCombo"));
            auto *pw = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorPageWidth"));
            CHECK145(unit && pw, "145d: unit box or page width box missing");
            if (unit && pw) {
                unit->setCurrentIndex(unit->findData(int(MultiLayer::UnitPx)));
                pump145();
                pw->setValue(400.0);
                pump145();
                CHECK145(ml->pageUnit() == MultiLayer::UnitMm
                                 && std::fabs(ml->pageHeightPhysical() - 60.0) < 0.005,
                         "145d: typing the width in px moved the height to "
                                 << ml->pageHeightPhysical() << " mm");
                CHECK145(std::fabs(ml->pageWidthPhysical() - 400.0 / 96.0 * 25.4) < 0.01,
                         "145d: 400 px gave a width of " << ml->pageWidthPhysical() << " mm");
                unit->setCurrentIndex(unit->findData(int(MultiLayer::UnitMm)));
                pump145();
            }
        }

        // 145e: with the aspect ratio kept, frame edits keep the exact ratio (it used to be
        // taken again from the frame rounded to 0.1 mm and drift)
        {
            const double r = 16.0 / 9.0;
            ml->setKeepAspectRatio(true);
            ml->setTargetAspectRatio(r);
            for (double wMm : { 61.3, 77.7, 52.9, 90.1, 48.4 })
                ml->setFrameSizeMm(QSizeF(wMm, wMm / r));
            CHECK145(std::fabs(ml->targetAspectRatio() - r) < 1e-9,
                     "145e: the kept ratio drifted to " << ml->targetAspectRatio());
            ml->setKeepAspectRatio(false);
        }

        // 145f: a new series colour keeps an opaque, hatched fill (a bar) as it is
        if (QwtPlotCurve *c = g->curve(0)) {
            c->setBrush(QBrush(QColor(10, 20, 30), Qt::BDiagPattern));
            CurveStyleOps::applySeriesColor(c, QColor(200, 30, 40), true);
            CHECK145(c->brush().style() == Qt::BDiagPattern,
                     "145f: the fill pattern became " << int(c->brush().style()));
            CHECK145(c->brush().color().alpha() == 255
                             && c->brush().color().rgb() == QColor(200, 30, 40).rgb(),
                     "145f: the fill became alpha " << c->brush().color().alpha());
        }
    }

    GraphMiniToolbar::setMiniToolbarEnabled(prevMini);
    qApp->setProperty("torigraph_noninteractive", true);
    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    QApplication::setQuitOnLastWindowClosed(prevQuit);

    // 145g: with no graph window left from before, a graph plotted from a worksheet goes
    // beside it, narrower if need be, and not over the worksheet's right-hand columns (with the
    // 320 px inspector a 1442 px window has less room than the default graph window needs).
    // A place the user left a graph window last time is kept (Suite 52d), so this runs in a new
    // window with its own empty settings.
    {
        const QString ini = QDir::tempPath()
                + QStringLiteral("/torigraph_suite145g_%1.ini").arg(qint64(GetCurrentProcessId()));
        QFile::remove(ini);
        const QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
        qputenv("TORIGRAPH_SETTINGS_INI", ini.toLocal8Bit());
        qApp->setProperty("torigraph_noninteractive", true);
        auto *w2 = new ApplicationWindow();
        w2->applyUserSettings();
        // Side-by-side placement beside the source worksheet applies in ToriGraph free-MDI mode.
        w2->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        // Fresh ToriGraph windows default to TabbedView (Suite 136 S-3); switch to free MDI to test
        // side-by-side placement beside the source worksheet.
        w2->setTabbedWorkspaceView(false);
        w2->confirmCloseTable = false;
        w2->confirmClosePlot2D = false;
        w2->resize(1442, 900);
        w2->show();
        pump145();
        Table *t2 = w2->newTable(QStringLiteral("Beside145"), 6, 2);
        if (t2) {
            for (int r = 0; r < 6; ++r) {
                t2->setCell(r, 0, r * 1.0);
                t2->setCell(r, 1, r * 3.0);
            }
            QWidget *vp = t2->parentWidget();
            const int vpW = vp ? vp->width() : 0;
            // Leave 460 px to the right of the worksheet: less than the default graph window.
            t2->setGeometry(0, 0, qMax(300, vpW - 8 - 4 - 460), 420);
            w2->activateSubWindow(t2);
            pump145();
            MultiLayer *ml2 = w2->multilayerPlot(
                    t2, QStringList() << QStringLiteral("Beside145_2"), Graph::LineSymbols);
            pump145(30);
            CHECK145(ml2 != nullptr, "145g: no graph");
            if (ml2 && vpW > 900) {
                const QRect tg = t2->geometry();
                const QRect gg = ml2->geometry();
                CHECK145(gg.left() > tg.right(),
                         "145g: the graph window (x " << gg.left() << ") covers the worksheet"
                                                     << " (right " << tg.right() << ")");
                CHECK145(gg.right() <= vpW,
                         "145g: the graph window runs out of the workspace (" << gg.right()
                                                                             << " > " << vpW
                                                                             << ")");
            } else if (ml2) {
                std::cout << "[INFO] 145g skipped: workspace only " << vpW << " px wide\n";
            }
        }
        w2->savedProject();
        w2->setOleEmbeddedMode(true);
        delete w2;
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        if (prevIni.isEmpty())
            qunsetenv("TORIGRAPH_SETTINGS_INI");
        else
            qputenv("TORIGRAPH_SETTINGS_INI", prevIni);
        QFile::remove(ini);
    }

    if (g145Failures == 0)
        std::cout << "[PASS] Suite 145 inspector and mini toolbar widths\n";
    return g145Failures;
}
