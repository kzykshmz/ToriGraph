#include "ole_test_common.h"

#include "AxesDialog.h"
#include "CanvasInlineTextEditor.h"
#include "CurvesDialog.h"
#include "DataPickerTool.h"
#include "I18nJapanese.h"
#include "Legend.h"
#include "OriginStyleUiManager.h"
#include "PlotCurve.h"
#include "PlotDialog.h"
#include "Table.h"
#include "TextDialog.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QTabWidget>
#include <QTreeWidget>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 156: Wave 4 OriginPro GUI fixes (DataPickerTool floating Data Info,
//            Legend relative frame pinning, AxesDialog Origin tabs/title/routing,
//            Origin rich text escapes + round-trip, New Layer(Axes) + Extract,
//            Double-Y Right-Y auto color sync, Multi-curve Y title B-05,
//            Layer Contents B-06, PlotDialog Group/DropLine/Label/Auto tabs A-29)
// =============================================================================

namespace {

int g156Failures = 0;

#define CHECK156(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 156" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g156Failures;                                                                        \
        }                                                                                          \
    } while (0)

void pump156(int ms = 30)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}

class AxesDialog156Probe : public AxesDialog
{
public:
    AxesDialog156Probe() : AxesDialog() {}
    QTabWidget *tabs() { return &generalDialog; }
    QRadioButton *majorCountRadio() const { return btnMajor; }
    QRadioButton *stepIntervalRadio() const { return btnStep; }
    QCheckBox *autoColorCheck() const { return boxAxisColorAuto; }
    QTextEdit *titleEdit() const { return boxTitle; }
    QPushButton *applyButton() const { return buttonApply; }
};

QWidget *findTabByTitlePrefix(QTabWidget *tw, const QString &enName, const QString &jaFallback = QString())
{
    if (!tw)
        return nullptr;
    for (int i = 0; i < tw->count(); ++i) {
        QString t = tw->tabText(i).trimmed();
        t.replace(QStringLiteral("&&"), QStringLiteral("&"));
        if (t == enName || t == QObject::tr(enName.toUtf8().constData())
            || (!jaFallback.isEmpty() && t == jaFallback)) {
            return tw->widget(i);
        }
    }
    return nullptr;
}

} // namespace

int runSuite156Wave4GraphDialogs(ApplicationWindow *mw)
{
    g156Failures = 0;
    struct InteractiveGuard156 {
        QVariant prevNonInteractive;
        QPointer<ApplicationWindow> win;
        bool prevHeadless = false;
        // The suite shows the shared main window and gives it the OriginPro look. Left shown, it
        // stayed the active window for every later suite: a key that a later test sent to a
        // widget of its own (hidden) window went to this window's shortcuts first, so Ctrl+V
        // pasted here instead of into the graph of Suite 165 B-63 (CI only, where all suites run
        // in one process). Put the window back as it was.
        bool prevVisible = false;
        ApplicationWindow::UiStyle prevStyle = ApplicationWindow::UiStyle::ToriGraph;
        QSize prevSize;
        explicit InteractiveGuard156(ApplicationWindow *appWin)
            : prevNonInteractive(qApp ? qApp->property("torigraph_noninteractive") : QVariant())
            , win(appWin)
            , prevHeadless(appWin ? appWin->isHeadlessMode() : false)
            , prevVisible(appWin && appWin->isVisible())
            , prevStyle(appWin ? appWin->uiStyle() : ApplicationWindow::UiStyle::ToriGraph)
            , prevSize(appWin ? appWin->size() : QSize())
        {
            if (qApp)
                qApp->setProperty("torigraph_noninteractive", false);
            if (win)
                win->setHeadlessMode(false);
        }
        ~InteractiveGuard156()
        {
            if (qApp)
                qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
            if (win) {
                win->setHeadlessMode(prevHeadless);
                if (win->uiStyle() != prevStyle)
                    win->setUiStyle(prevStyle, false);
                if (!prevVisible && win->isVisible())
                    win->hide();
                win->resize(prevSize);
                for (int i = 0; i < 10; ++i)
                    QApplication::processEvents();
            }
        }
    } interactiveGuard(mw);

    ApplicationWindow *w = mw ? mw : new ApplicationWindow();
    w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
    w->resize(1280, 820);
    w->show();
    pump156(50);

    // -------------------------------------------------------------------------
    // 156a: A-06 DataPickerTool floating Data Info chip + column Long Name
    // -------------------------------------------------------------------------
    {
        Table *t = w->newTable("DataReader156", 5, 2);
        CHECK156(t != nullptr, "a: newTable failed");
        t->setColLongName(0, QStringLiteral("Time"));
        t->setColLongName(1, QStringLiteral("Voltage Output"));
        t->setColUnits(1, QStringLiteral("V"));
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 10));
        }

        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        CHECK156(ml != nullptr && ml->activeGraph() != nullptr, "a: plot failed");
        ml->resize(700, 520);
        ml->show();
        pump156(40);

        Graph *g = ml->activeGraph();
        QwtPlotCurve *cv = g->curve(0);
        CHECK156(cv != nullptr, "a: curve 0 null");

        w->showCursor();
        pump156(30);
        auto *picker = dynamic_cast<DataPickerTool *>(g->activeTool());
        CHECK156(picker != nullptr, "a: DataPickerTool not active after showCursor()");
        if (picker) {
            picker->selectPoint(cv, 2);
            pump156(30);
            QWidget *popup = picker->infoPopupWidget();
            const QString infoTxt = picker->dataInfoText();
            CHECK156(popup != nullptr && popup->isVisible(),
                     "a: A-06 Data Info floating popup should be visible after selecting a point");
            CHECK156(infoTxt.contains(QStringLiteral("Voltage Output")),
                     "a: A-06 Data Info should display column Long Name");
            CHECK156(infoTxt.contains(QStringLiteral("3")) && infoTxt.contains(QStringLiteral("30")),
                     "a: A-06 Data Info should display X, Y, and index");
            if (popup && popup->isVisible()) {
                const QPoint ptPx(g->plotWidget()->transform(cv->xAxis(), cv->x(2)),
                                  g->plotWidget()->transform(cv->yAxis(), cv->y(2)));
                const QPoint ptGlobal = g->plotWidget()->canvas()->mapToGlobal(ptPx);
                CHECK156(!popup->frameGeometry().contains(ptGlobal),
                         "a: A-06 Data Info popup should not overlap selected crosshair point");
                if (QScreen *scr = QGuiApplication::screenAt(popup->frameGeometry().center())) {
                    CHECK156(scr->availableGeometry().contains(popup->frameGeometry()),
                             "a: A-06 Data Info popup should stay clamped inside screen bounds");
                }
            }
            g->setActiveTool(nullptr);
            pump156(20);
        }
        ml->askOnCloseEvent(false);
        t->askOnCloseEvent(false);
        ml->close();
        t->close();
        pump156();
    }

    // -------------------------------------------------------------------------
    // 156b: A-07 Legend layer-frame relative position pinning across zoom/rescale
    // -------------------------------------------------------------------------
    {
        Table *t = w->newTable("LegendPin156", 10, 2);
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r * r));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        CHECK156(ml != nullptr && ml->activeGraph() != nullptr, "b: plot failed");
        ml->resize(720, 520);
        ml->show();
        pump156(40);

        Graph *g = ml->activeGraph();
        Legend *leg = g->legend();
        CHECK156(g->isLegendFramePinned(), "b: A-07 legend frame pinning should default ON");
        CHECK156(leg != nullptr && leg->isVisible(), "b: legend should exist");

        // Place legend inside plot frame around relative (0.65, 0.15)
        const QRect canvasRc0 = g->plotWidget()->canvas()->rect();
        leg->setOrigin(QPoint(qRound(canvasRc0.width() * 0.65), qRound(canvasRc0.height() * 0.15)));
        g->captureLegendRelativePos();
        g->replot();
        pump156(20);

        const QPointF relBefore = g->legendRelativePos();
        const QRect legRectBefore = leg->rect();
        CHECK156(relBefore.x() > 0.1 && relBefore.x() < 0.9 && relBefore.y() > 0.05
                         && relBefore.y() < 0.9,
                 "b: A-07 legendRelativePos should be normalized inside frame");

        // Zoom in dramatically via setScale + Plot::zoomAxisAroundPos / panAxisByPixels
        g->setScale(QwtPlot::xBottom, 5.0, 9.0);
        g->setScale(QwtPlot::yLeft, 20.0, 80.0);
        g->plotWidget()->replot();
        pump156(20);
        CHECK156(leg->isVisible(), "b: legend disappeared after zoom setScale");
        const QRect canvasAfterZoom = g->plotWidget()->canvas()->rect();
        CHECK156(canvasAfterZoom.intersects(leg->rect()),
                 "b: A-07 pinned legend escaped canvas after setScale zoom");
        CHECK156(std::abs(leg->rect().left() - legRectBefore.left()) <= 3
                         && std::abs(leg->rect().top() - legRectBefore.top()) <= 3,
                 "b: A-07 pinned legend pixel position drifted after scale change");

        // Pan / autoScale (Ctrl+R style rescale): legend stays pinned at the exact same relative
        // coordinates (relX, relY) inside the layer frame even when tick label widths resize canvas.
        g->setAutoScale();
        g->replot();
        pump156(20);
        const QPointF relAfterAuto = g->legendRelativePos();
        const QRect canvasAfterAuto = g->plotWidget()->canvas()->rect();
        const int expectedLeft = qBound(2, qRound(relBefore.x() * double(canvasAfterAuto.width())),
                                        qMax(2, canvasAfterAuto.width() - leg->rect().width() - 2));
        const int expectedTop = qBound(2, qRound(relBefore.y() * double(canvasAfterAuto.height())),
                                       qMax(2, canvasAfterAuto.height() - leg->rect().height() - 2));
        CHECK156(leg->isVisible() && std::abs(relAfterAuto.x() - relBefore.x()) < 0.01
                         && std::abs(relAfterAuto.y() - relBefore.y()) < 0.01
                         && std::abs(leg->rect().left() - expectedLeft) <= 3
                         && std::abs(leg->rect().top() - expectedTop) <= 3,
                 "b: A-07 pinned legend drifted from relative layer-frame position during rescale");

        // Undo / copy snapshot preserves legendRelX/Y and pinned flag
        const QString snap = ml->captureUndoSnapshot();
        CHECK156(snap.contains(QStringLiteral("legendPinned=\"1\""))
                         && snap.contains(QStringLiteral("legendRelX=")),
                 "b: A-07 serialization missing legendPinned / legendRelX");

        ml->askOnCloseEvent(false);
        t->askOnCloseEvent(false);
        ml->close();
        t->close();
        pump156();
    }

    // -------------------------------------------------------------------------
    // 156c: A-09 AxesDialog tabs/title/labels & axis dblclick region routing
    // -------------------------------------------------------------------------
    {
        Table *t = w->newTable("Axes156", 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r * 2));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        Graph *g = ml->activeGraph();
        ml->show();
        pump156(30);

        AxesDialog156Probe dlg;
        dlg.setGraph(g);
        dlg.setCurrentScale(QwtScaleDraw::BottomScale);
        pump156(20);

        const QString dlgTitle = dlg.windowTitle();
        CHECK156(dlgTitle.contains(QStringLiteral("Layer 1"))
                         || dlgTitle.contains(QStringLiteral("レイヤ1")),
                 "c: A-09 AxesDialog title should include Layer number ('X Axis - Layer 1')");

        QTabWidget *tw = dlg.tabs();
        CHECK156(tw != nullptr && tw->count() == 8,
                 "c: A-09 AxesDialog should organize into 8 Origin tabs");
        if (tw) {
            CHECK156(findTabByTitlePrefix(tw, QStringLiteral("Scale"), QStringLiteral("スケール")) != nullptr,
                     "c: missing Scale tab");
            CHECK156(findTabByTitlePrefix(tw, QStringLiteral("Tick Labels"), QStringLiteral("目盛りラベル")) != nullptr,
                     "c: missing Tick Labels tab");
            CHECK156(findTabByTitlePrefix(tw, QStringLiteral("Title"), QStringLiteral("タイトル")) != nullptr,
                     "c: missing Title tab");
            CHECK156(findTabByTitlePrefix(tw, QStringLiteral("Grid"), QStringLiteral("グリッド")) != nullptr,
                     "c: missing Grid tab");
            CHECK156(findTabByTitlePrefix(tw, QStringLiteral("Line & Ticks"), QStringLiteral("線と目盛り")) != nullptr,
                     "c: missing Line & Ticks tab");
            CHECK156(findTabByTitlePrefix(tw, QStringLiteral("Special Ticks"), QStringLiteral("特殊な目盛りラベル")) != nullptr,
                     "c: missing Special Ticks tab");
            CHECK156(findTabByTitlePrefix(tw, QStringLiteral("Reference Lines"), QStringLiteral("参照線")) != nullptr,
                     "c: missing Reference Lines tab");
            CHECK156(findTabByTitlePrefix(tw, QStringLiteral("Break"), QStringLiteral("ブレーク")) != nullptr,
                     "c: missing Break tab");
        }
        CHECK156(dlg.majorCountRadio() != nullptr
                         && (dlg.majorCountRadio()->text().contains(QStringLiteral("Count"))
                             || dlg.majorCountRadio()->text().contains(QStringLiteral("本数"))),
                 "c: A-09 Major Ticks radio should clearly indicate Count");
        CHECK156(dlg.stepIntervalRadio() != nullptr
                         && (dlg.stepIntervalRadio()->text().contains(QStringLiteral("Interval"))
                             || dlg.stepIntervalRadio()->text().contains(QStringLiteral("間隔"))),
                 "c: A-09 Step radio should clearly indicate Interval");

        // Double-click routing tabs
        dlg.showLineTicksPage();
        CHECK156(tw && tw->tabText(tw->currentIndex())
                         == (findTabByTitlePrefix(tw, QStringLiteral("Line & Ticks"), QStringLiteral("線と目盛り"))
                                     ? tw->tabText(tw->indexOf(findTabByTitlePrefix(
                                               tw, QStringLiteral("Line & Ticks"), QStringLiteral("線と目盛り"))))
                                     : QString()),
                 "c: showLineTicksPage did not activate Line & Ticks tab");
        dlg.showTitlePage();
        CHECK156(tw && tw->currentWidget()
                         == findTabByTitlePrefix(tw, QStringLiteral("Title"), QStringLiteral("タイトル")),
                 "c: showTitlePage did not activate Title tab");
        dlg.showAxesPage();
        CHECK156(tw && tw->currentWidget()
                         == findTabByTitlePrefix(tw, QStringLiteral("Tick Labels"), QStringLiteral("目盛りラベル")),
                 "c: showAxesPage did not activate Tick Labels tab");

        // Double-click classification on Graph axis widget (axis line near top edge of xBottom)
        if (QwtScaleWidget *swB = g->plotWidget()->axisWidget(QwtPlot::xBottom)) {
            w->activateSubWindow(ml);
            pump156(20);
            QString openedTab;
            QTimer::singleShot(30, qApp, [&openedTab]() {
                if (auto *ad = qobject_cast<AxesDialog *>(QApplication::activeModalWidget())) {
                    if (QTabWidget *adTw = ad->findChild<QTabWidget *>())
                        openedTab = adTw->tabText(adTw->currentIndex());
                    ad->reject();
                }
            });
            const QPoint linePt = g->scalePicker ? g->scalePicker->scaleTicksRect(swB).center()
                                                 : QPoint(swB->width() / 2, 2);
            QMouseEvent dblLine(QEvent::MouseButtonDblClick, linePt, swB->mapToGlobal(linePt),
                                Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(swB, &dblLine);
            pump156(30);
            if (openedTab != QStringLiteral("Line && Ticks")
                && openedTab != QStringLiteral("Line & Ticks")
                && openedTab != QStringLiteral("線と目盛り"))
                std::cerr << "[INFO 156c] openedTab='" << openedTab.toStdString() << "'" << std::endl;
            CHECK156(openedTab == QObject::tr("Line && Ticks")
                             || openedTab == QStringLiteral("Line && Ticks")
                             || openedTab == QStringLiteral("Line & Ticks")
                             || openedTab == QStringLiteral("線と目盛り"),
                     "c: Double-clicking axis line did not open Line & Ticks tab");

            // Also verify double-clicking tick labels area opens Tick Labels tab
            QString openedLabelsTab;
            QTimer::singleShot(30, qApp, [&openedLabelsTab]() {
                if (auto *ad = qobject_cast<AxesDialog *>(QApplication::activeModalWidget())) {
                    if (QTabWidget *adTw = ad->findChild<QTabWidget *>())
                        openedLabelsTab = adTw->tabText(adTw->currentIndex());
                    ad->reject();
                }
            });
            const int lblY = g->scalePicker ? qMin(swB->height() - 4,
                                                   g->scalePicker->scaleTicksRect(swB).bottom() + 8)
                                            : (swB->height() - 4);
            const QPoint lblPt(swB->width() / 2, lblY);
            QMouseEvent dblLbl(QEvent::MouseButtonDblClick, lblPt, swB->mapToGlobal(lblPt),
                               Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(swB, &dblLbl);
            pump156(30);
            CHECK156(openedLabelsTab == QObject::tr("Tick Labels")
                             || openedLabelsTab == QStringLiteral("Tick Labels")
                             || openedLabelsTab == QStringLiteral("目盛りラベル"),
                     "c: Double-clicking tick labels did not open Tick Labels tab");
        }

        ml->askOnCloseEvent(false);
        t->askOnCloseEvent(false);
        ml->close();
        t->close();
        pump156();
    }

    // -------------------------------------------------------------------------
    // 156d: A-19 Origin rich text escapes (\+ \- \i \b \u \g \f: \c) & round-trip
    // -------------------------------------------------------------------------
    {
        const QString converted = CanvasInlineTextEditor::normalizeOriginRichText(
                QStringLiteral("\\b(Bold) \\i(Ital) \\u(Under) H\\-(2)O\\+(2+) \\g(a)\\g(D) "
                               "\\f:Arial(Font) \\c2(Red) \\c{1}"));
        CHECK156(converted.contains(QStringLiteral("<b>Bold</b>")), "d: \\b() failed");
        CHECK156(converted.contains(QStringLiteral("<i>Ital</i>")), "d: \\i() failed");
        CHECK156(converted.contains(QStringLiteral("<u>Under</u>")), "d: \\u() failed");
        CHECK156(converted.contains(QStringLiteral("H<sub>2</sub>O<sup>2+</sup>")),
                 "d: \\-()/\\+() failed");
        CHECK156(converted.contains(QStringLiteral("\u03B1"))
                         && converted.contains(QStringLiteral("\u0394")),
                 "d: \\g() Greek conversion failed");
        CHECK156(converted.contains(QStringLiteral("face=\"Arial\"")), "d: \\f:font() failed");
        CHECK156(converted.contains(QStringLiteral("color=\"#FF0000\""), Qt::CaseInsensitive),
                 "d: \\c2() failed");
        CHECK156(converted.contains(QStringLiteral("\\c{1}")), "d: \\c{1} legend token mangled");

        const QString roundTrip = CanvasInlineTextEditor::htmlToOriginRichText(
                QStringLiteral("H<sub>2</sub>O<sup>2+</sup> <b>B</b> <i>I</i> <u>U</u>"));
        CHECK156(roundTrip.contains(QStringLiteral("\\-(2)"))
                         && roundTrip.contains(QStringLiteral("\\+(2+)"))
                         && roundTrip.contains(QStringLiteral("\\b(B)"))
                         && roundTrip.contains(QStringLiteral("\\i(I)"))
                         && roundTrip.contains(QStringLiteral("\\u(U)")),
                 "d: htmlToOriginRichText round-trip failed");

        TextDialog td(TextDialog::TextMarker, w);
        td.setText(QStringLiteral("H<sub>2</sub>O"));
        QString appliedText;
        QObject::connect(&td, &TextDialog::values, &td,
                         [&appliedText](const QString &txt, int, int, const QFont &,
                                        const QColor &, const QColor &) { appliedText = txt; });
        QMetaObject::invokeMethod(&td, "apply", Qt::DirectConnection);
        CHECK156(appliedText == QStringLiteral("H<sub>2</sub>O"),
                 "d: untouched TextDialog rich text should preserve stored HTML");

        td.setText(QStringLiteral("CO\\-(2)"));
        // Modify slightly so apply() processes typed text
        td.setText(QStringLiteral("CO_x"));
        QMetaObject::invokeMethod(&td, "apply", Qt::DirectConnection);
        // Now verify normalizeOriginRichText on \g(m) from TextDialog edit
        const QString typedGreek =
                CanvasInlineTextEditor::normalizeTypedRichText(QStringLiteral("\\g(m)m"));
        CHECK156(typedGreek == QStringLiteral("\u03BCm"),
                 "d: normalizeTypedRichText should convert \\g(m) to mu");

        // Verify AxesDialog Title tab Origin round-trip (untouched raw preserved + edit normalized)
        Table *at = w->newTable("AxisTitleRT156", 4, 2);
        for (int r = 0; r < 4; ++r) {
            at->setCell(r, 0, double(r));
            at->setCell(r, 1, double(r * 2));
        }
        MultiLayer *aml = w->multilayerPlot(at, QStringList() << at->colName(1), Graph::Line);
        Graph *ag = aml->activeGraph();
        ag->setAxisTitle(QwtPlot::xBottom, QStringLiteral("H<sub>2</sub>O"));
        ag->setAxisTitleAuto(QwtPlot::xBottom, false);
        aml->show();
        pump156(25);

        AxesDialog156Probe adlg;
        adlg.setGraph(ag);
        adlg.setCurrentScale(QwtScaleDraw::BottomScale);
        if (QTabWidget *atw = adlg.tabs()) {
            if (QWidget *titleTab = findTabByTitlePrefix(atw, QStringLiteral("Title"), QStringLiteral("タイトル")))
                atw->setCurrentWidget(titleTab);
        }
        pump156(20);
        CHECK156(adlg.titleEdit() != nullptr
                         && adlg.titleEdit()->toPlainText() == QStringLiteral("H\\-(2)O"),
                 "d: AxesDialog Title tab should show Origin escapes H\\-(2)O");
        if (adlg.applyButton()) {
            // Untouched Apply must preserve raw stored HTML
            QMetaObject::invokeMethod(&adlg, "markAxisDirty", Qt::DirectConnection);
            adlg.applyButton()->click();
            pump156(20);
            CHECK156(ag->axisTitle(QwtPlot::xBottom) == QStringLiteral("H<sub>2</sub>O"),
                     "d: untouched AxesDialog Title Apply should preserve raw HTML");

            // Edited Title with Origin escapes must normalize and commit
            if (adlg.titleEdit()) {
                adlg.titleEdit()->setPlainText(QStringLiteral("H\\-(2)O + \\g(a)"));
                pump156(15);
                adlg.applyButton()->click();
                pump156(20);
                const QString updated = ag->axisTitle(QwtPlot::xBottom);
                CHECK156(updated.contains(QStringLiteral("<sub>2</sub>"))
                                 && updated.contains(QStringLiteral("\u03B1")),
                         "d: edited AxesDialog Title should normalize Origin escapes");
            }
        }
        adlg.close();

        // Re-entering openForLegendOrText while an uncommitted new text editor is active must not UAF
        Legend *tmpNote = ag->newLegend(QStringLiteral(" "));
        long tmpKey = -1;
        for (int tid : ag->textMarkerKeys()) {
            if (ag->textMarker(tid) == tmpNote) {
                tmpKey = tid;
                break;
            }
        }
        if (tmpKey >= 0) {
            if (CanvasInlineTextEditor *ed1 = CanvasInlineTextEditor::openForLegendOrText(
                        ag, tmpKey, -1, QRect(120, 120, 60, 24))) {
                ed1->setNewTextAnnotation(aml->captureUndoSnapshot());
                CanvasInlineTextEditor *ed2 = CanvasInlineTextEditor::openForLegendOrText(
                        ag, tmpKey, -1, QRect(120, 120, 60, 24));
                CHECK156(ed2 == nullptr,
                         "d: openForLegendOrText should return nullptr when s_active discards uncommitted text");
            }
        }
        aml->askOnCloseEvent(false);
        at->askOnCloseEvent(false);
        aml->close();
        at->close();
        pump156(20);
    }

    // -------------------------------------------------------------------------
    // 156e: A-25 New Layer (Axes) presets + Extract to Graph / Extract to Layers
    // -------------------------------------------------------------------------
    {
        Table *t = w->newTable("Layers156", 6, 3);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r + 1));
            t->setCell(r, 2, double((r + 1) * 10));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                           Graph::LineSymbols);
        CHECK156(ml != nullptr && ml->layers() == 1, "e: initial graph failed");
        ml->resize(760, 560);
        ml->show();
        pump156(40);
        Graph *g1 = ml->layer(1);
        const QRect g1Geo = g1->geometry();

        // Standard Bottom-X + Left-Y (no confirmation dialog!)
        w->addLayer();
        pump156(20);
        CHECK156(ml->layers() == 2, "e: addLayer failed");
        Graph *gStd = ml->activeGraph();
        CHECK156(gStd != nullptr && gStd != g1 && gStd->geometry() == g1Geo,
                 "e: Standard addLayer should keep existing layer dimensions and activate new layer");

        // Linked Top-X, Linked Right-Y, Linked Top-X + Right-Y
        ml->setActiveGraph(g1);
        w->addLinkedTopXLayer();
        Graph *gLTop = ml->activeGraph();
        CHECK156(gLTop != nullptr && gLTop != g1 && gLTop->linkedParentLayer() == g1
                         && gLTop->plotWidget()->axisEnabled(QwtPlot::xTop)
                         && !gLTop->plotWidget()->axisEnabled(QwtPlot::yRight),
                 "e: addLinkedTopXLayer failed");

        ml->setActiveGraph(g1);
        w->addLinkedRightYLayer();
        Graph *gLRight = ml->activeGraph();
        CHECK156(gLRight != nullptr && gLRight != g1 && gLRight->linkedParentLayer() == g1
                         && gLRight->plotWidget()->axisEnabled(QwtPlot::yRight)
                         && !gLRight->plotWidget()->axisEnabled(QwtPlot::xTop),
                 "e: addLinkedRightYLayer failed");

        ml->setActiveGraph(g1);
        w->addLinkedTopRightLayer();
        Graph *gLBoth = ml->activeGraph();
        CHECK156(gLBoth != nullptr && gLBoth != g1 && gLBoth->linkedParentLayer() == g1
                         && gLBoth->plotWidget()->axisEnabled(QwtPlot::xTop)
                         && gLBoth->plotWidget()->axisEnabled(QwtPlot::yRight),
                 "e: addLinkedTopRightLayer failed to enable Top-X + Right-Y and activate child");

        // Independent Right-Y, Top-X, Top-X + Right-Y
        ml->setActiveGraph(g1);
        w->addIndependentRightYLayer();
        Graph *gIRight = ml->activeGraph();
        CHECK156(gIRight != nullptr && gIRight != g1 && gIRight->linkedParentLayer() == nullptr
                         && gIRight->plotWidget()->axisEnabled(QwtPlot::yRight)
                         && !gIRight->plotWidget()->axisEnabled(QwtPlot::xTop),
                 "e: addIndependentRightYLayer failed");

        ml->setActiveGraph(g1);
        w->addIndependentTopXLayer();
        Graph *gITop = ml->activeGraph();
        CHECK156(gITop != nullptr && gITop != g1 && gITop->linkedParentLayer() == nullptr
                         && gITop->plotWidget()->axisEnabled(QwtPlot::xTop)
                         && !gITop->plotWidget()->axisEnabled(QwtPlot::yRight),
                 "e: addIndependentTopXLayer failed");

        ml->setActiveGraph(g1);
        w->addIndependentTopRightLayer();
        Graph *gIBoth = ml->activeGraph();
        CHECK156(gIBoth != nullptr && gIBoth != g1 && gIBoth->linkedParentLayer() == nullptr
                         && gIBoth->plotWidget()->axisEnabled(QwtPlot::xTop)
                         && gIBoth->plotWidget()->axisEnabled(QwtPlot::yRight),
                 "e: addIndependentTopRightLayer failed");

        // Extract to Graph + Extract to Layers on clean 2-curve graph
        MultiLayer *mlExt = w->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                              Graph::LineSymbols);
        mlExt->show();
        pump156(30);
        w->activateSubWindow(mlExt);
        w->extractToGraph();
        pump156(30);
        MultiLayer *mlExtracted = qobject_cast<MultiLayer *>(w->activeWindow());
        CHECK156(mlExtracted != nullptr && mlExtracted != mlExt
                         && mlExtracted->activeGraph() != nullptr
                         && mlExtracted->activeGraph()->curves() == 2,
                 "e: extractToGraph failed to create standalone graph window with curves");

        w->activateSubWindow(mlExt);
        w->extractToLayers();
        pump156(30);
        CHECK156(mlExt->layers() == 2 && mlExt->layer(1)->curves() == 1
                         && mlExt->layer(2)->curves() == 1,
                 "e: extractToLayers failed to split 2 curves into 2 layers");

        if (mlExtracted && mlExtracted != mlExt) {
            mlExtracted->askOnCloseEvent(false);
            mlExtracted->close();
        }
        mlExt->askOnCloseEvent(false);
        ml->askOnCloseEvent(false);
        t->askOnCloseEvent(false);
        mlExt->close();
        ml->close();
        t->close();
        pump156();
    }

    // -------------------------------------------------------------------------
    // 156f: A-27 Double-Y Right-Y auto color sync + B-05 + B-06
    // -------------------------------------------------------------------------
    {
        Table *t = w->newTable("DoubleY156", 5, 3);
        t->setColLongName(0, QStringLiteral("X Axis"));
        t->setColLongName(1, QStringLiteral("Velocity"));
        t->setColLongName(2, QStringLiteral("Acceleration"));
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r + 1));
            t->setCell(r, 2, double((r + 1) * 100));
        }

        // B-05: Plotting 1st curve then adding 2nd curve keeps first curve's Long Name
        MultiLayer *mlB5 = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        Graph *gB5 = mlB5->activeGraph();
        CHECK156(gB5->axisTitle(QwtPlot::yLeft).contains(QStringLiteral("Velocity")),
                 "f: B-05 initial Y title missing Velocity");
        gB5->insertCurve(t, t->colName(0), t->colName(2), Graph::LineSymbols);
        gB5->refreshAutoAxisTitlesFromColumns();
        CHECK156(gB5->axisTitle(QwtPlot::yLeft).contains(QStringLiteral("Velocity")),
                 "f: B-05 2nd curve wiped first curve's Long Name from Y axis title");

        // A-27: Assign to Right Y Axis + auto color tracking
        gB5->setCurveAxes(1, QwtPlot::xBottom, QwtPlot::yRight);
        pump156(20);
        const QColor c1Col = gB5->curve(1)->pen().color();
        CHECK156(gB5->isAxisColorAuto(QwtPlot::yRight),
                 "f: A-27 Right-Y color auto tracking did not turn ON on Right-Y assignment");
        CHECK156(gB5->axisColor(QwtPlot::yRight) == c1Col
                         && gB5->axisNumbersColor(QwtPlot::yRight) == c1Col
                         && gB5->axisTitleColor(QwtPlot::yRight) == c1Col,
                 "f: A-27 Right-Y line/ticks/numbers/title color did not sync to curve 1");

        // Change curve 1 color -> Right-Y follows automatically!
        QPen newPen = gB5->curve(1)->pen();
        newPen.setColor(QColor(QStringLiteral("#008844")));
        gB5->curve(1)->setPen(newPen);
        gB5->replot();
        pump156(20);
        CHECK156(gB5->axisColor(QwtPlot::yRight) == QColor(QStringLiteral("#008844"))
                         && gB5->axisNumbersColor(QwtPlot::yRight)
                                 == QColor(QStringLiteral("#008844"))
                         && gB5->axisTitleColor(QwtPlot::yRight) == QColor(QStringLiteral("#008844")),
                 "f: A-27 Right-Y axis did not automatically follow updated curve color");

        // B-06: Layer icon double-click / CurvesDialog opens as "Layer Contents" beside graph
        mlB5->show();
        w->activateSubWindow(mlB5);
        pump156(20);
        w->showCurvesDialog();
        pump156(30);
        CurvesDialog *cd = nullptr;
        for (QWidget *tl : QApplication::topLevelWidgets()) {
            if (auto *d = qobject_cast<CurvesDialog *>(tl); d && d->isVisible()) {
                cd = d;
                break;
            }
        }
        CHECK156(cd != nullptr, "f: B-06 CurvesDialog did not open");
        if (cd) {
            CHECK156(cd->windowTitle() == QObject::tr("Layer Contents")
                             || cd->windowTitle() == QStringLiteral("Layer Contents")
                             || cd->windowTitle() == QStringLiteral("レイヤの内容"),
                     "f: B-06 CurvesDialog title should be 'Layer Contents'");
            cd->close();
        }

        mlB5->askOnCloseEvent(false);
        t->askOnCloseEvent(false);
        mlB5->close();
        t->close();
        pump156();
    }

    // -------------------------------------------------------------------------
    // 156g: A-29 PlotDialog Group / Drop Line / Label tabs & Auto color
    // -------------------------------------------------------------------------
    {
        Table *t = w->newTable("Group156", 5, 3);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r + 1));
            t->setCell(r, 2, double(r + 3));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                           Graph::LineSymbols);
        ml->show();
        pump156(30);
        Graph *g = ml->activeGraph();

        PlotDialog pd(true, w);
        pd.setMultiLayer(ml);
        pd.selectCurve(0);
        pd.show();
        pump156(20);

        QTabWidget *tw = pd.findChild<QTabWidget *>();
        CHECK156(tw != nullptr, "g: PlotDialog QTabWidget missing");
        if (tw) {
            QWidget *groupW =
                    findTabByTitlePrefix(tw, QStringLiteral("Group"), QStringLiteral("グループ"));
            QWidget *dropW = findTabByTitlePrefix(tw, QStringLiteral("Drop Line"),
                                                  QStringLiteral("ドロップライン"));
            QWidget *labelW =
                    findTabByTitlePrefix(tw, QStringLiteral("Label"), QStringLiteral("ラベル"));
            CHECK156(groupW != nullptr && dropW != nullptr && labelW != nullptr,
                     "g: A-29 PlotDialog missing Group / Drop Line / Label tabs");

            if (groupW) {
                tw->setCurrentWidget(groupW);
                pump156(20);
                auto *depRadio = pd.findChild<QRadioButton *>(QStringLiteral("PlotDialogGroupDependent"));
                auto *lineInc = pd.findChild<QComboBox *>(QStringLiteral("PlotDialogGroupLineIncrement"));
                auto *symInc = pd.findChild<QComboBox *>(QStringLiteral("PlotDialogGroupSymbolIncrement"));
                auto *cmCombo = pd.findChild<QComboBox *>(QStringLiteral("PlotDialogGroupColorMode"));
                CHECK156(depRadio && lineInc && symInc && cmCombo,
                         "g: A-29 Group tab controls missing");
                if (depRadio && lineInc && symInc && cmCombo) {
                    depRadio->setChecked(true);
                    cmCombo->setCurrentIndex(0);   // Auto (Palette)
                    lineInc->setCurrentIndex(1);   // Cycle Line Styles
                    symInc->setCurrentIndex(3);    // Shapes + Hollow Alternate
                    pump156(20);
                    QPushButton *applyBtn = nullptr;
                    for (QPushButton *pb : pd.findChildren<QPushButton *>()) {
                        if (pb->text().contains(QStringLiteral("Apply"))
                            || pb->text().contains(QStringLiteral("適用"))) {
                            applyBtn = pb;
                            break;
                        }
                    }
                    if (applyBtn)
                        applyBtn->click();
                    else
                        pd.accept();
                    pump156(30);

                    CHECK156(g->curve(0)->pen().style() != g->curve(1)->pen().style(),
                             "g: A-29 Cycle Line Styles did not increment curve 1 style");
                    CHECK156(g->curve(0)->symbol().style() != g->curve(1)->symbol().style(),
                             "g: A-29 Cycle Symbol Shapes did not increment curve 1 symbol");
                    CHECK156(Graph::isSymbolWhiteHollow(g->curve(1)->symbol())
                                     != Graph::isSymbolWhiteHollow(g->curve(0)->symbol()),
                             "g: A-29 Shapes + Hollow Alternate did not alternate hollow state");

                    // Test By Points (Colormap)
                    cmCombo->setCurrentIndex(3);
                    pump156(20);
                    if (applyBtn)
                        applyBtn->click();
                    pump156(20);
                    auto *dc0 = dynamic_cast<DataCurve *>(g->curve(0));
                    CHECK156(dc0 != nullptr && dc0->hasPointColorMap(),
                             "g: A-29 By Points (Colormap) did not activate PointColorMap");

                    // Test Drop Line tab -> Vertical Drop Lines
                    QWidget *dropW = pd.findChild<QWidget *>(QStringLiteral("PlotDialogDropLinePage"));
                    auto *dropVert =
                            pd.findChild<QCheckBox *>(QStringLiteral("PlotDialogDropLineVertical"));
                    CHECK156(dropW != nullptr && dropVert != nullptr,
                             "g: PlotDialog Drop Line tab/controls missing");
                    if (dropW && dropVert) {
                        tw->setCurrentWidget(dropW);
                        pump156(15);
                        dropVert->setChecked(true);
                        if (applyBtn)
                            applyBtn->click();
                        pump156(20);
                        auto *pc0 = dynamic_cast<PlotCurve *>(g->curve(0));
                        CHECK156(pc0 && pc0->hasVerticalDropLines()
                                         && g->curve(0)->style() == QwtPlotCurve::Lines,
                                 "g: Drop Line Vertical Drop Lines should draw additively without replacing Line style");
                        dropVert->setChecked(false);
                        if (applyBtn)
                            applyBtn->click();
                        pump156(20);
                    }

                    // Test Label tab -> curveLabelSpec + canvas rendering + snapshot serialization
                    QWidget *labelW = pd.findChild<QWidget *>(QStringLiteral("PlotDialogLabelPage"));
                    auto *lblEnable =
                            pd.findChild<QCheckBox *>(QStringLiteral("PlotDialogDataLabelsEnable"));
                    auto *lblFmt =
                            pd.findChild<QComboBox *>(QStringLiteral("PlotDialogDataLabelFormat"));
                    auto *lblSize =
                            pd.findChild<QSpinBox *>(QStringLiteral("PlotDialogDataLabelSize"));
                    CHECK156(labelW && lblEnable && lblFmt && lblSize,
                             "g: PlotDialog Label tab/controls missing");
                    if (labelW && lblEnable && lblFmt && lblSize) {
                        const QImage beforeLblImg = g->plotWidget()->grab().toImage();
                        tw->setCurrentWidget(labelW);
                        pump156(15);
                        lblEnable->setChecked(true);
                        lblFmt->setCurrentIndex(1); // (X, Y)
                        lblSize->setValue(12);
                        if (applyBtn)
                            applyBtn->click();
                        pump156(25);

                        const Graph::CurveLabelSpec spec = g->curveLabelSpec(0);
                        CHECK156(spec.enabled && spec.format == 1 && spec.fontSize == 12,
                                 "g: Label tab did not commit CurveLabelSpec to Graph");
                        const QImage afterLblImg = g->plotWidget()->grab().toImage();
                        CHECK156(beforeLblImg != afterLblImg,
                                 "g: CurveLabelSpec enabled did not render visible pixels on canvas");

                        const QString snap = ml->captureUndoSnapshot();
                        CHECK156(snap.contains(QStringLiteral("<ToriCurveLabels")),
                                 "g: CurveLabelSpec missing from Graph serialization snapshot");
                        Graph::CurveLabelSpec disabled;
                        g->setCurveLabelSpec(0, disabled);
                        ml->restoreSnapshotInPlace(w, snap);
                        pump156(20);
                        if (Graph *gRestored = ml->activeGraph()) {
                            const Graph::CurveLabelSpec rSpec = gRestored->curveLabelSpec(0);
                            CHECK156(rSpec.enabled && rSpec.format == 1 && rSpec.fontSize == 12,
                                     "g: CurveLabelSpec did not round-trip across snapshot restore");
                        }
                    }
                }
            }
        }
        pd.close();
        ml->askOnCloseEvent(false);
        t->askOnCloseEvent(false);
        ml->close();
        t->close();
        pump156();
    }

    if (!mw)
        w->close();

    if (g156Failures == 0)
        std::cout << "[PASS] Suite 156: Wave 4 Graph & Dialogs OriginPro fixes\n";
    else
        std::cerr << "[FAIL] Suite 156: " << g156Failures << " failure(s)\n";
    return g156Failures == 0 ? 0 : 1;
}
