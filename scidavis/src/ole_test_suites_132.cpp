#include "ole_test_common.h"
#include "LayoutLint.h"

#include <QElapsedTimer>
#include <QImage>
#include <QPainter>
#include <QToolButton>
#include <QUndoStack>

#include <iostream>

// =============================================================================
// Suite 132: text that leaves the page, is cut off or overlaps (GUI 改良 項目 2・8)
//   132a a plain graph on a journal page has no problem (no false alarm)
//   132b a huge, long axis title is found (outside the page / cut off)
//   132c a legend moved off the page is found
//   132d an annotation on the legend, and a legend over the tick labels, are found
//   132e "Auto-adjust Margins" brings a frame pushed off the page back, one Undo step restores
//   132f a frame too large for the page is shrunk; a fixed frame size follows the shrink
//   132g the monitor is debounced, never runs for repaints, never notifies non-interactively,
//        and the developer overlay is a sibling of the page (not exported)
//   132h every sample dataset is checked and the result is printed (INFO, not a failure)
//   132i "Auto-adjust Margins" leaves a y title longer than the page (40 pt, X-Y sample) alone
//        and says why (the frame used to be crushed to a few px), and still fixes a 20 pt one
// =============================================================================

namespace {

int g132Failures = 0;

#define CHECK132(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 132: " << msg << " (line " << __LINE__ << ")" << std::endl;       \
            ++g132Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard132
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard132()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard132()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump132(int ms = 60)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

//! The test windows are never shown, so Qt keeps their resize events pending, and the page lays
//! its panels out again when they arrive. grab() delivers them as showing the window would, so
//! the check sees the layout the user would see.
void settle132(MultiLayer *ml)
{
    if (ml && ml->canvasWidget())
        (void)ml->canvasWidget()->grab();
    pump132(20);
}

MultiLayer *makeGraph132(ApplicationWindow *w, const QString &tableName)
{
    Table *t = w->newTable(tableName, 8, 2);
    if (!t)
        return nullptr;
    for (int r = 0; r < 8; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r * r));
    }
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << (tableName + QStringLiteral("_2")),
                                       Graph::LineSymbols);
    if (ml) {
        ml->applyStylePresetById(QStringLiteral("isij_85mm"));
        pump132();
        settle132(ml);
    }
    return ml;
}

void dumpReport132(const char *tag, const LayoutLint::Report &rep)
{
    for (const QString &line : rep.logLines())
        std::cout << "[INFO] 132 " << tag << ": " << line.toStdString() << "\n";
}

bool hasProblem132(const LayoutLint::Report &rep, LayoutLint::ElementKind ek,
                   LayoutLint::ProblemKind pk)
{
    for (const LayoutLint::Problem &p : rep.problems) {
        if (p.kind == pk && (p.element.kind == ek || p.other.kind == ek))
            return true;
    }
    return false;
}

int countLayoutFixable132(const LayoutLint::Report &rep)
{
    return rep.count(LayoutLint::ProblemKind::OutsidePage);
}

//! With TG132_DUMP_DIR set, saves the page with the text boxes (blue) and problems (red) drawn
//! over it, to compare the boxes with what is drawn.
void debugDump132(MultiLayer *ml, const LayoutLint::Report &rep, const QString &name)
{
    const QString dir = qEnvironmentVariable("TG132_DUMP_DIR");
    if (dir.isEmpty() || !ml || !ml->canvasWidget())
        return;
    QImage img = ml->canvasWidget()->grab().toImage();
    QPainter p(&img);
    p.setPen(QPen(QColor(0, 160, 255), 1));
    for (const LayoutLint::TextElement &e : rep.elements)
        p.drawRect(e.rect);
    p.setPen(QPen(Qt::red, 1));
    for (const LayoutLint::Problem &pr : rep.problems)
        p.drawRect(pr.element.rect);
    p.end();
    img.save(dir + QLatin1Char('/') + name + QStringLiteral(".png"));
}
} // namespace

int runSuite132LayoutLint(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 132: text outside the page / cut off / overlapping...\n";
    g132Failures = 0;
    NonInteractiveGuard132 guard;
    using LayoutLint::ElementKind;
    using LayoutLint::ProblemKind;

    ApplicationWindow *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmCloseTable = false;
    w->confirmClosePlot2D = false;
    w->confirmCloseFolder = false;

    // ---- 132a: a plain graph has no problem --------------------------------------------
    MultiLayer *mlA = makeGraph132(w, QStringLiteral("Lint132A"));
    CHECK132(mlA && mlA->activeGraph(), "132a: graph not created");
    if (mlA && mlA->activeGraph()) {
        const LayoutLint::Report rep = LayoutLint::check(mlA);
        CHECK132(!rep.elements.isEmpty(), "132a: no text elements collected");
        int titles = 0, ticks = 0;
        for (const LayoutLint::TextElement &e : rep.elements) {
            titles += (e.kind == ElementKind::AxisTitle) ? 1 : 0;
            ticks += (e.kind == ElementKind::TickLabel) ? 1 : 0;
        }
        CHECK132(titles >= 2, "132a: axis titles found " << titles);
        CHECK132(ticks >= 4, "132a: tick labels found " << ticks);
        CHECK132(rep.page.isValid() && rep.pxPerMm > 1.0, "132a: page / scale missing");
        dumpReport132("132a", rep);
        debugDump132(mlA, rep, QStringLiteral("a"));
        CHECK132(rep.isClean(),
                 "132a: false alarm on a plain graph (" << rep.problems.size() << " problems)");
        QString msg;
        CHECK132(!LayoutLint::autoAdjustMargins(mlA, &msg),
                 "132a: auto-adjust changed a clean graph");
    }

    // ---- 132b: huge long axis title ----------------------------------------------------
    MultiLayer *mlB = makeGraph132(w, QStringLiteral("Lint132B"));
    if (mlB && mlB->activeGraph()) {
        Graph *g = mlB->activeGraph();
        g->setAxisTitle(QwtPlot::xBottom,
                        QStringLiteral("A very long axis title that cannot fit the axis at all, "
                                       "Nominal strain, e / %"));
        QFont f = g->axisTitleFont(QwtPlot::xBottom);
        f.setPointSizeF(40.0);
        g->setAxisTitleFont(QwtPlot::xBottom, f);
        g->replot();
        settle132(mlB);
        const LayoutLint::Report rep = LayoutLint::check(mlB);
        dumpReport132("132b", rep);
        CHECK132(hasProblem132(rep, ElementKind::AxisTitle, ProblemKind::OutsidePage)
                         || hasProblem132(rep, ElementKind::AxisTitle, ProblemKind::Clipped),
                 "132b: the huge axis title was not reported");
        bool english = false;
        for (const LayoutLint::Problem &p : rep.problems) {
            if (p.element.kind == ElementKind::AxisTitle
                && (p.describeEnglish() == QStringLiteral("Axis title extends beyond the page")
                    || p.describeEnglish() == QStringLiteral("Axis title is cut off")))
                english = true;
            CHECK132(!p.describe().isEmpty() && !p.describe(true).isEmpty(),
                     "132b: empty description");
        }
        CHECK132(english, "132b: English description of the axis title problem");
    }

    // ---- 132c: legend moved off the page -----------------------------------------------
    MultiLayer *mlC = makeGraph132(w, QStringLiteral("Lint132C"));
    if (mlC && mlC->activeGraph()) {
        Graph *g = mlC->activeGraph();
        Legend *leg = g->legend();
        if (!leg)
            leg = g->newLegend();
        CHECK132(leg != nullptr, "132c: no legend");
        if (leg) {
            g->setLegendVisible(true);
            const int cw = g->plotWidget()->canvas()->width();
            leg->setOrigin(QPoint(cw + 2000, 20));
            g->replot();
            settle132(mlC);
            const LayoutLint::Report rep = LayoutLint::check(mlC);
            dumpReport132("132c", rep);
            CHECK132(hasProblem132(rep, ElementKind::Legend, ProblemKind::OutsidePage),
                     "132c: legend off the page not reported");
        }
    }

    // ---- 132d: overlaps ----------------------------------------------------------------
    MultiLayer *mlD = makeGraph132(w, QStringLiteral("Lint132D"));
    if (mlD && mlD->activeGraph()) {
        Graph *g = mlD->activeGraph();
        Legend *leg = g->legend();
        if (!leg)
            leg = g->newLegend();
        if (leg) {
            g->setLegendVisible(true);
            leg->setOrigin(QPoint(40, 40));
            Legend *note = g->newLegend(QStringLiteral("Annotation on the legend"));
            CHECK132(note != nullptr, "132d: annotation not created");
            if (note)
                note->setOrigin(QPoint(44, 44));
            g->replot();
            settle132(mlD);
            LayoutLint::Report rep = LayoutLint::check(mlD);
            dumpReport132("132d-1", rep);
            CHECK132(hasProblem132(rep, ElementKind::Annotation, ProblemKind::Overlap),
                     "132d: annotation over the legend not reported");

            if (note)
                note->setOrigin(QPoint(60, g->plotWidget()->canvas()->height() / 2));
            // the legend over the left tick labels (outside the frame on purpose)
            leg->setOrigin(QPoint(-40, g->plotWidget()->canvas()->height() / 3));
            g->replot();
            settle132(mlD);
            rep = LayoutLint::check(mlD);
            dumpReport132("132d-2", rep);
            CHECK132(hasProblem132(rep, ElementKind::Legend, ProblemKind::LegendOverlapsOuterText),
                     "132d: legend over the tick labels not reported");
        }
    }

    // ---- 132e: auto-adjust moves the frame back, one Undo step -------------------------
    MultiLayer *mlE = makeGraph132(w, QStringLiteral("Lint132E"));
    if (mlE && mlE->activeGraph()) {
        Graph *g = mlE->activeGraph();
        const QRect frame0 = MultiLayer::layerFrameRect(g);
        const QRect shifted = frame0.translated(-frame0.left() + 4, 0); // y title off the page
        MultiLayer::setLayerFrameRect(g, shifted);
        g->replot();
        pump132();
        const LayoutLint::Report rep0 = LayoutLint::check(mlE);
        dumpReport132("132e-before", rep0);
        CHECK132(countLayoutFixable132(rep0) > 0, "132e: shifted frame shows no problem");
        const QRect shiftedFrame = MultiLayer::layerFrameRect(g);
        const QSizeF fixedBefore = mlE->hasFixedFrameSize() ? mlE->frameSizeMm() : QSizeF();
        const int undoBefore = mlE->undoStack() ? mlE->undoStack()->count() : -1;
        QString msg;
        const bool changed = LayoutLint::autoAdjustMargins(mlE, &msg);
        std::cout << "[INFO] 132e: " << msg.toStdString() << "\n";
        CHECK132(changed, "132e: auto-adjust did nothing");
        const LayoutLint::Report rep1 = LayoutLint::check(mlE);
        dumpReport132("132e-after", rep1);
        CHECK132(countLayoutFixable132(rep1) == 0, "132e: text still outside the page");
        g = mlE->activeGraph();
        const QRect frame1 = g ? MultiLayer::layerFrameRect(g) : QRect();
        CHECK132(frame1.size() == shiftedFrame.size(),
                 "132e: moving was enough, but the frame size changed "
                         << frame1.width() << "x" << frame1.height() << " vs "
                         << shiftedFrame.width() << "x" << shiftedFrame.height());
        if (mlE->hasFixedFrameSize() && fixedBefore.isValid())
            CHECK132(mlE->frameSizeMm() == fixedBefore, "132e: fixed frame size changed");
        CHECK132(mlE->undoStack() && mlE->undoStack()->count() == undoBefore + 1,
                 "132e: not exactly one undo step ("
                         << (mlE->undoStack() ? mlE->undoStack()->count() : -1) << " vs "
                         << undoBefore << ")");
        if (mlE->undoStack()) {
            mlE->undoStack()->undo();
            pump132();
            Graph *gu = mlE->activeGraph() ? mlE->activeGraph() : mlE->layer(1);
            const QRect frameU = gu ? MultiLayer::layerFrameRect(gu) : QRect();
            CHECK132(qAbs(frameU.left() - shiftedFrame.left()) <= 1
                             && qAbs(frameU.top() - shiftedFrame.top()) <= 1
                             && qAbs(frameU.width() - shiftedFrame.width()) <= 1,
                     "132e: Undo did not bring the shifted frame back (" << frameU.left() << ","
                                                                         << frameU.top() << ")");
        }
    }

    // ---- 132f: a frame too large for the page is shrunk --------------------------------
    MultiLayer *mlF = makeGraph132(w, QStringLiteral("Lint132F"));
    if (mlF && mlF->activeGraph()) {
        Graph *g = mlF->activeGraph();
        mlF->adoptCurrentFrameSize();
        const QSizeF fixed0 = mlF->frameSizeMm();
        const QRect page = mlF->canvasWidget()->rect();
        const QRect frame0 = MultiLayer::layerFrameRect(g);
        // the frame as large as the page: the axis text cannot fit any more
        MultiLayer::setLayerFrameRect(
                g, QRect(page.left() + 6, page.top() + 6, page.width() - 12, page.height() - 12));
        mlF->recordFrameSizeFromCanvasPx(page.width() - 12, page.height() - 12);
        g->replot();
        pump132();
        const QSizeF fixedBig = mlF->frameSizeMm();
        const LayoutLint::Report rep0 = LayoutLint::check(mlF);
        dumpReport132("132f-before", rep0);
        CHECK132(countLayoutFixable132(rep0) > 0, "132f: oversized frame shows no problem");
        QString msg;
        CHECK132(LayoutLint::autoAdjustMargins(mlF, &msg), "132f: auto-adjust did nothing");
        std::cout << "[INFO] 132f: " << msg.toStdString() << "\n";
        const LayoutLint::Report rep1 = LayoutLint::check(mlF);
        dumpReport132("132f-after", rep1);
        CHECK132(countLayoutFixable132(rep1) == 0, "132f: text still outside the page");
        g = mlF->activeGraph();
        const QRect frame1 = g ? MultiLayer::layerFrameRect(g) : QRect();
        CHECK132(frame1.width() < page.width() - 12 && frame1.height() < page.height() - 12,
                 "132f: the frame did not shrink");
        CHECK132(mlF->hasFixedFrameSize() && mlF->frameSizeMm().width() < fixedBig.width() - 0.5,
                 "132f: fixed frame size not updated (" << mlF->frameSizeMm().width() << " vs "
                                                        << fixedBig.width() << ")");
        std::cout << "[INFO] 132f: frame " << frame0.width() << "x" << frame0.height() << " -> "
                  << frame1.width() << "x" << frame1.height() << " px, fixed size "
                  << fixed0.width() << " -> " << mlF->frameSizeMm().width() << " mm\n";
        // a relayout keeps the fixed size and the text still fits
        mlF->arrangeLayers(false, false);
        settle132(mlF);
        const LayoutLint::Report rep2 = LayoutLint::check(mlF);
        dumpReport132("132f-relayout", rep2);
        CHECK132(countLayoutFixable132(rep2) == 0, "132f: text outside the page after relayout");
        if (mlF->undoStack()) {
            mlF->undoStack()->undo();
            settle132(mlF);
            CHECK132(qAbs(mlF->frameSizeMm().width() - fixedBig.width()) < 0.2,
                     "132f: Undo did not restore the fixed frame size ("
                             << mlF->frameSizeMm().width() << " vs " << fixedBig.width() << ")");
        }
    }

    // ---- 132i: a title longer than the page is left alone; an ordinary one is fixed ------
    // Auto-adjust used to treat the room a y title needs above / below the frame as fixed and
    // shrank the frame to make room; but the title is centred on the axis, so shrinking only
    // made it stick out further, and four rounds crushed the frame to a few px (2 -> 12
    // problems). A title longer than the page has to be left alone, with the reason.
    const QString longTitle = QStringLiteral("Response, <i>Y</i> / arb. units");
    auto checkLeftAlone = [&](MultiLayer *ml, const char *tag) {
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK132(g != nullptr, tag << ": graph not created");
        if (!g)
            return;
        QFont f = g->axisTitleFont(QwtPlot::yLeft);
        f.setPointSizeF(40.0);
        g->setAxisTitleFont(QwtPlot::yLeft, f);
        g->replot();
        settle132(ml);
        const LayoutLint::Report rep0 = LayoutLint::check(ml);
        dumpReport132(tag, rep0);
        CHECK132(hasProblem132(rep0, ElementKind::AxisTitle, ProblemKind::OutsidePage),
                 tag << ": the 40 pt y title leaving the page was not reported");
        const QRect frame0 = MultiLayer::layerFrameRect(g);
        const int undoBefore = ml->undoStack() ? ml->undoStack()->count() : -1;
        QString msg;
        const bool changed = LayoutLint::autoAdjustMargins(ml, &msg);
        std::cout << "[INFO] " << tag << ": " << msg.toStdString() << "\n";
        pump132();
        g = ml->activeGraph();
        const QRect frame1 = g ? MultiLayer::layerFrameRect(g) : QRect();
        const LayoutLint::Report rep1 = LayoutLint::check(ml);
        dumpReport132(tag, rep1);
        std::cout << "[INFO] " << tag << ": frame " << frame0.width() << "x" << frame0.height()
                  << " -> " << frame1.width() << "x" << frame1.height() << ", problems "
                  << rep0.problems.size() << " -> " << rep1.problems.size() << "\n";
        CHECK132(frame1.width() >= frame0.width() * 9 / 10
                         && frame1.height() >= frame0.height() * 9 / 10,
                 tag << ": the plot frame was crushed (" << frame1.width() << "x" << frame1.height()
                     << ")");
        CHECK132(rep1.problems.size() <= rep0.problems.size(),
                 tag << ": auto-adjust made it worse (" << rep0.problems.size() << " -> "
                     << rep1.problems.size() << ")");
        CHECK132(!changed && frame1 == frame0,
                 tag << ": the layout changed although the margins cannot fix the title");
        CHECK132(ml->undoStack() && ml->undoStack()->count() == undoBefore,
                 tag << ": an Undo step was left behind");
        // the reason, in English or in Japanese
        CHECK132(msg.contains(QStringLiteral("longer than the height of the page"))
                         || msg.contains(QStringLiteral("ページの高さより長い")),
                 tag << ": the message does not say why (" << msg.toStdString() << ")");
    };
    {
        // the X-Y sample (pixel page), as reported
        const bool prevTabbed132 = w->isTabbedWorkspaceView();
        if (prevTabbed132)
            w->setTabbedWorkspaceView(false);
        Table *tbl = nullptr;
        Matrix *mtx = nullptr;
        MultiLayer *mlI = CurveMathTools::loadSampleDataset(w, QStringLiteral("intro_simple_xy"),
                                                            true, &tbl, &mtx);
        if (mlI)
            mlI->showNormal();
        settle132(mlI);
        checkLeftAlone(mlI, "132i-sample");
        if (prevTabbed132)
            w->setTabbedWorkspaceView(true);
        // a journal page (85 mm), where the frame could be shrunk
        MultiLayer *mlJ = makeGraph132(w, QStringLiteral("Lint132J"));
        if (mlJ && mlJ->activeGraph())
            mlJ->activeGraph()->setAxisTitle(QwtPlot::yLeft, longTitle);
        checkLeftAlone(mlJ, "132i-85mm");
    }
    {
        // an ordinary overflow (20 pt title, frame pushed to the left edge) is still fixed
        MultiLayer *mlK = makeGraph132(w, QStringLiteral("Lint132K"));
        Graph *g = mlK ? mlK->activeGraph() : nullptr;
        CHECK132(g != nullptr, "132i-20pt: graph not created");
        if (g) {
            g->setAxisTitle(QwtPlot::yLeft, longTitle);
            QFont f = g->axisTitleFont(QwtPlot::yLeft);
            f.setPointSizeF(20.0);
            g->setAxisTitleFont(QwtPlot::yLeft, f);
            g->replot();
            settle132(mlK);
            const QRect fr = MultiLayer::layerFrameRect(g);
            MultiLayer::setLayerFrameRect(g, fr.translated(-fr.left() + 4, 0));
            g->replot();
            pump132();
            const LayoutLint::Report rep0 = LayoutLint::check(mlK);
            dumpReport132("132i-20pt-before", rep0);
            CHECK132(countLayoutFixable132(rep0) > 0, "132i-20pt: the title shows no problem");
            const QRect frame0 = MultiLayer::layerFrameRect(g);
            const int undoBefore = mlK->undoStack() ? mlK->undoStack()->count() : -1;
            QString msg;
            CHECK132(LayoutLint::autoAdjustMargins(mlK, &msg),
                     "132i-20pt: the title was not adjusted");
            std::cout << "[INFO] 132i-20pt: " << msg.toStdString() << "\n";
            pump132();
            const LayoutLint::Report rep1 = LayoutLint::check(mlK);
            dumpReport132("132i-20pt-after", rep1);
            CHECK132(countLayoutFixable132(rep1) == 0, "132i-20pt: the title is still outside");
            g = mlK->activeGraph();
            const QRect frame1 = g ? MultiLayer::layerFrameRect(g) : QRect();
            std::cout << "[INFO] 132i-20pt: frame " << frame0.width() << "x" << frame0.height()
                      << " -> " << frame1.width() << "x" << frame1.height() << "\n";
            CHECK132(frame1.width() >= frame0.width() * 6 / 10
                             && frame1.height() >= frame0.height() * 6 / 10,
                     "132i-20pt: the fix crushed the frame (" << frame1.width() << "x"
                                                              << frame1.height() << ")");
            CHECK132(mlK->undoStack() && mlK->undoStack()->count() == undoBefore + 1,
                     "132i-20pt: not exactly one undo step");
        }
    }

    // ---- 132g: monitor behaviour -------------------------------------------------------
    if (mlB) {
        LayoutLintMonitor *mon = LayoutLintMonitor::find(mlB);
        CHECK132(mon != nullptr, "132g: graph window has no monitor");
        if (mon) {
            // non-interactive: no timer, no notice
            mon->schedule();
            CHECK132(!mon->isScheduled(), "132g: scheduled in a non-interactive context");
            mon->runNow();
            CHECK132(!mon->lastReport().isClean(), "132g: monitor missed the axis title");
            CHECK132(!mon->isNoticeShown(), "132g: notice shown in a non-interactive context");

            // interactive: several changes in a row give one check after the debounce
            qApp->setProperty("torigraph_noninteractive", false);
            const int c0 = mon->checksRun();
            for (int i = 0; i < 5; ++i)
                emit mlB->modifiedPlot();
            CHECK132(mon->isScheduled(), "132g: not scheduled after a change");
            CHECK132(mon->checksRun() == c0, "132g: checked before the debounce");
            pump132(LayoutLintMonitor::debounceMs() + 400);
            CHECK132(mon->checksRun() == c0 + 1,
                     "132g: expected one debounced check, got " << (mon->checksRun() - c0));
            CHECK132(mon->isNoticeShown(), "132g: no notice for the axis title");
            if (mon->noticeButton())
                std::cout << "[INFO] 132g: notice \"" << mon->noticeButton()->text().toStdString()
                          << "\"\n";
            // repaints never run the check
            const int c1 = mon->checksRun();
            for (int i = 0; i < 5; ++i) {
                if (mlB->canvasWidget())
                    mlB->canvasWidget()->repaint();
                if (mlB->activeGraph())
                    mlB->activeGraph()->plotWidget()->repaint();
            }
            pump132(LayoutLintMonitor::debounceMs() + 200);
            CHECK132(mon->checksRun() == c1, "132g: a repaint ran the check");
            qApp->setProperty("torigraph_noninteractive", true);
            mon->runNow();
            CHECK132(!mon->isNoticeShown(), "132g: notice kept in a non-interactive context");

            // developer overlay: a sibling of the page, so exports never show it
            LayoutLint::setOverlayEnabled(true);
            QWidget *ov = mon->overlayWidget();
            CHECK132(ov != nullptr && !ov->isHidden(), "132g: overlay not shown");
            if (ov) {
                CHECK132(ov->parentWidget() != mlB->canvasWidget()
                                 && !mlB->canvasWidget()->isAncestorOf(ov),
                         "132g: overlay is inside the page");
                CHECK132(ov->geometry() == mlB->canvasWidget()->geometry(),
                         "132g: overlay does not cover the page");
            }
            LayoutLint::setOverlayEnabled(false);
            CHECK132(!ov || ov->isHidden(), "132g: overlay not hidden again");
        }
    }

    // ---- 132h: every sample dataset (INFO only) ----------------------------------------
    {
        const QVector<CurveMathTools::SampleDatasetInfo> samples =
                CurveMathTools::listSampleDatasets();
        int withProblems = 0;
        for (const CurveMathTools::SampleDatasetInfo &s : samples) {
            Table *tbl = nullptr;
            Matrix *mtx = nullptr;
            MultiLayer *ml = CurveMathTools::loadSampleDataset(w, s.id, true, &tbl, &mtx);
            settle132(ml);
            if (!ml) {
                std::cout << "[INFO] 132h sample " << s.id.toStdString() << ": no graph\n";
                continue;
            }
            const LayoutLint::Report rep = LayoutLint::check(ml);
            debugDump132(ml, rep, s.id);
            if (rep.isClean()) {
                std::cout << "[INFO] 132h sample " << s.id.toStdString() << ": clean ("
                          << rep.elements.size() << " text elements)\n";
                continue;
            }
            ++withProblems;
            std::cout << "[INFO] 132h sample " << s.id.toStdString() << ": " << rep.problems.size()
                      << " problem(s)\n";
            for (const QString &line : rep.logLines())
                std::cout << "[INFO] 132h   " << line.toStdString() << "\n";
        }
        std::cout << "[INFO] 132h: " << withProblems << " of " << samples.size()
                  << " samples have layout problems\n";
    }

    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    if (g132Failures == 0)
        std::cout << "[PASS] Suite 132 layout lint passed" << std::endl;
    return g132Failures == 0 ? 0 : 1;
}
