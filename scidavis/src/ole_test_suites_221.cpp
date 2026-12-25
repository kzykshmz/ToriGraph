/***************************************************************************
    File                 : ole_test_suites_221.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 221: direct-click mini toolbar,
                           4-edge canvas frame hit-testing, tick-number typography,
                           unified 1-click label cards, non-export hover/selection
                           overlays, Undo/delete lifecycle safety, GUI 1.0.0
                           default-expanded inspector, side-by-side workspace tiling,
                           EN/JA branding checks, and narrow toolbar wrapping.
                           221a: 4-edge canvas frame hit-testing & Axis scale/step/
                                 width card (including top mirror sync, divideByFactor,
                                 invalid input validation, and Undo/Redo).
                           221b: tick-number click emphasis, typography, layerFrameRect
                                 invariance, InspectorLockAllAxesFont scope, Undo/Redo.
                           221c: 1-click unified label card for axis title, graph title,
                                 multi-curve legend row 2, and text annotation (hybrid
                                 in-place x2/x^2 toggle + unfocused inline editor fallback,
                                 symbol prefix preservation, layerFrameRect invariance,
                                 Undo/Redo).
                           221d: hover highlight visibility, PNG/SVG non-export parity,
                                 and dirty inline edit Undo/delete UAF safety.
                           221e: GUI 1.0.0 default-expanded inspector for active graphs,
                                 side-by-side first-plot placement & toolbar button,
                                 narrow 520px wrapping across 4 targets, EN/JA zero
                                 competitor branding, and unresolvedIconNames() empty.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "CanvasInlineTextEditor.h"
#include "Graph.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "IconLoader.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "ScaleDraw.h"
#include "ScalePicker.h"
#include "Table.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFontInfo>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPen>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>
#include <qwt_plot.h>
#include <qwt_plot_canvas.h>
#include <qwt_scale_div.h>
#include <qwt_scale_widget.h>
#include <qwt_text.h>
#include <qwt_text_label.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

namespace {

int g221Failures = 0;

#define CHECK221(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 221" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g221Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump221(int ms = 40)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct EnvGuard221
{
    QByteArray key;
    QByteArray prev;
    bool hadPrev = false;
    EnvGuard221(const char *k, const QString &val) : key(k), hadPrev(qEnvironmentVariableIsSet(k))
    {
        if (hadPrev)
            prev = qgetenv(k);
        qputenv(k, QFile::encodeName(val));
    }
    ~EnvGuard221()
    {
        if (hadPrev)
            qputenv(key.constData(), prev);
        else
            qunsetenv(key.constData());
    }
    EnvGuard221(const EnvGuard221 &) = delete;
    EnvGuard221 &operator=(const EnvGuard221 &) = delete;
};

struct AppOwner221
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    bool prevMiniEnabled = true;

    explicit AppOwner221(ApplicationWindow *w, int width = 1440, int height = 900)
        : win(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed()),
          prevMiniEnabled(GraphMiniToolbar::isMiniToolbarEnabled())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (win) {
            win->applyUserSettings();
            win->confirmCloseTable = false;
            win->confirmCloseMatrix = false;
            win->confirmClosePlot2D = false;
            win->confirmClosePlot3D = false;
            win->confirmCloseFolder = false;
            win->confirmCloseNotes = false;
            win->resize(width, height);
            win->show();
            pump221(50);
        }
    }

    ~AppOwner221()
    {
        if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
            bar->cancelScheduledAndHide();
        if (CanvasInlineTextEditor *ed = CanvasInlineTextEditor::activeEditor()) {
            ed->close();
            pump221(20);
        }
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            win = nullptr;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
        GraphMiniToolbar::setMiniToolbarEnabled(prevMiniEnabled);
    }

    AppOwner221(const AppOwner221 &) = delete;
    AppOwner221 &operator=(const AppOwner221 &) = delete;
};

void click221(QWidget *target, const QPoint &pos, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    if (!target)
        return;
    const QPoint gp = target->mapToGlobal(pos);
    QMouseEvent press(QEvent::MouseButtonPress, pos, gp, Qt::LeftButton, Qt::LeftButton, mods);
    QCoreApplication::sendEvent(target, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, gp, Qt::LeftButton, Qt::NoButton, mods);
    QCoreApplication::sendEvent(target, &release);
}

void moveMouse221(QWidget *target, const QPoint &pos)
{
    if (!target)
        return;
    const QPoint gp = target->mapToGlobal(pos);
    QMouseEvent mv(QEvent::MouseMove, pos, gp, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(target, &mv);
}

void key221(QWidget *target, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    if (!target)
        return;
    QKeyEvent ev(QEvent::KeyPress, key, mods);
    QCoreApplication::sendEvent(target, &ev);
}

bool showBar221(GraphMiniToolbar *bar)
{
    if (!bar)
        return false;
    QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
    pump221(25);
    return !bar->isHidden();
}

template<typename T>
T *visibleChild221(QWidget *parent, const QString &name)
{
    if (!parent)
        return nullptr;
    for (T *w : parent->findChildren<T *>(name)) {
        if (!w->isHidden())
            return w;
    }
    return nullptr;
}

void focusInlineEdit221(QLineEdit *ed)
{
    if (!ed)
        return;
    const QPoint c = ed->rect().center();
    QMouseEvent press(QEvent::MouseButtonPress, c, ed->mapToGlobal(c), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(ed, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, c, ed->mapToGlobal(c), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(ed, &release);
    pump221(25);
}

bool containsForbiddenOrigin221(const QString &text)
{
    static const QRegularExpression kOriginWord(QStringLiteral("\\bOrigin\\b"),
                                                QRegularExpression::CaseInsensitiveOption);
    return text.contains(QStringLiteral("OriginPro"), Qt::CaseInsensitive)
            || text.contains(QString::fromUtf8("Origin風"))
            || text.contains(QString::fromUtf8("Origin 風"))
            || text.contains(QString::fromUtf8("Origin モード"))
            || kOriginWord.match(text).hasMatch();
}

void checkWidgetTextsNoOriginBranding221(QWidget *root, const char *ctx)
{
    if (!root)
        return;
    auto checkStr = [&](const QString &s, const QString &who, const char *field) {
        if (!s.isEmpty()) {
            CHECK221(!containsForbiddenOrigin221(s),
                     "e(" << ctx << "): forbidden branding in " << who.toStdString() << "."
                          << field << " = '" << s.toStdString() << "'");
        }
    };
    for (QWidget *w : root->findChildren<QWidget *>()) {
        if (w->isHidden())
            continue;
        const QString who = w->objectName().isEmpty()
                ? QString::fromLatin1(w->metaObject()->className())
                : w->objectName();
        checkStr(w->toolTip(), who, "toolTip");
        checkStr(w->accessibleName(), who, "accessibleName");
        if (auto *lbl = qobject_cast<QLabel *>(w))
            checkStr(lbl->text(), who, "text");
        if (auto *btn = qobject_cast<QAbstractButton *>(w))
            checkStr(btn->text(), who, "text");
        if (auto *le = qobject_cast<QLineEdit *>(w))
            checkStr(le->placeholderText(), who, "placeholderText");
    }
}

void dumpWideBarChildren221(GraphMiniToolbar *bar, const char *tag)
{
    std::cerr << "[DEBUG 221" << tag << "] bar font '" << bar->font().family().toStdString()
              << "' -> '" << QFontInfo(bar->font()).family().toStdString() << "', width="
              << bar->width() << "\n";
    for (QWidget *cw : bar->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (cw->isHidden())
            continue;
        std::cerr << "[DEBUG 221" << tag << "]   " << cw->metaObject()->className() << " '"
                  << cw->objectName().toStdString() << "' x=" << cw->x() << " y=" << cw->y()
                  << " w=" << cw->width() << " hint=" << cw->sizeHint().width() << "\n";
    }
}

double parseDouble221(const QString &text, bool *ok)
{
    bool localOk = false;
    double v = QLocale::c().toDouble(text.trimmed(), &localOk);
    if (!localOk)
        v = QLocale().toDouble(text.trimmed(), &localOk);
    if (ok)
        *ok = localOk;
    return v;
}

bool near221(double a, double b, double tol = 1e-6)
{
    return std::fabs(a - b) <= tol;
}

QPoint tickNumbersPoint221(Graph *g, QwtScaleWidget *scale)
{
    if (!g || !g->scalePicker || !scale)
        return QPoint();
    const QRect sr = g->scalePicker->scaleRect(scale);
    const QRect tr = g->scalePicker->scaleTicksRect(scale).adjusted(-3, -3, 3, 3);
    const QRect ttl = g->scalePicker->titleRect(scale);
    const int x = sr.center().x();
    const int yTop = tr.bottom() + 2;
    const int yBot = (ttl.isEmpty() ? sr.bottom() : ttl.top()) - 2;
    for (int y = yTop; y <= yBot; ++y) {
        const QPoint pt(x, y);
        if (g->scalePicker->classifyScaleHit(scale, pt) == ScalePicker::AxisHitPart::TickNumbers)
            return pt;
    }
    return QPoint(x, (yTop + yBot) / 2);
}

QPoint findLegendRowPoint221(Legend *leg, int wantRow)
{
    if (!leg)
        return QPoint(-1, -1);
    const QRect lr = leg->rect();
    const int x = lr.center().x();
    for (int y = lr.top() + 2; y < lr.bottom() - 1; ++y) {
        const QPoint p(x, y);
        if (leg->itemIndexAt(p) == wantRow)
            return p;
    }
    return QPoint(-1, -1);
}

Table *createTwoCurveTable221(ApplicationWindow *win, const QString &name)
{
    Table *t = win->newTable(name, 6, 3);
    if (!t)
        return nullptr;
    t->setColName(0, QStringLiteral("X"));
    t->setColName(1, QStringLiteral("Alpha"));
    t->setColName(2, QStringLiteral("Beta"));
    for (int r = 0; r < 6; ++r) {
        t->setCell(r, 0, 2.0 + r * 1.2);
        t->setCell(r, 1, 30.0 + r * 6.0);
        t->setCell(r, 2, 25.0 + r * 4.5);
    }
    return t;
}

} // namespace

int runSuite221DirectClickGuiAndWorkspace(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 221: direct-click mini toolbar, overlays, "
                 "GUI 1.0.0 inspector, side-by-side workspace, and branding...\n";
    g221Failures = 0;

    // Isolated settings for 221a..221d so user preferences never leak in or out.
    const QString iniA = QDir::tempPath()
            + QStringLiteral("/torigraph_suite221a_%1.ini")
                      .arg(QCoreApplication::applicationPid());
    QFile::remove(iniA);

    {
        EnvGuard221 iniGuard("TORIGRAPH_SETTINGS_INI", iniA);
        AppOwner221 app(new ApplicationWindow(), 1440, 900);
        ApplicationWindow *win = app.win;
        win->switchToEnglish();
        win->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        win->setTabbedWorkspaceView(false);
        pump221(40);

        Table *t = createTwoCurveTable221(win, QStringLiteral("Direct221"));
        CHECK221(t != nullptr, ": failed to create source table");
        MultiLayer *ml = t ? win->multilayerPlot(t,
                                                 QStringList() << QStringLiteral("Alpha")
                                                               << QStringLiteral("Beta"),
                                                 Graph::LineSymbols)
                           : nullptr;
        CHECK221(ml != nullptr, ": failed to plot 2-curve graph");
        Graph *g = ml ? ml->activeGraph() : nullptr;
        Plot *p = g ? g->plotWidget() : nullptr;
        GraphInspectorDock *dock = win->graphInspectorDock();
        GraphMiniToolbar *bar = GraphMiniToolbar::instance();
        CHECK221(g && p && p->canvas() && bar, ": graph/plot/toolbar missing");

        if (ml && g && p && p->canvas() && bar) {
            win->activateSubWindow(ml);
            ml->resize(760, 560);
            ml->show();
            if (dock) {
                dock->setTargetMultiLayer(ml, true);
                dock->show();
            }

            // Box-Inward 2D plot with data well inside canvas edges so edge clicks never hit curves.
            g->applyFramePreset(Graph::FrameBoxInwardTicks);
            g->setScale(QwtPlot::xBottom, 0.0, 10.0, 2.0, 5, 5, 0, false);
            g->setScale(QwtPlot::yLeft, 0.0, 100.0, 20.0, 5, 5, 0, false);
            g->setAxisRangeUserFixed(QwtPlot::xBottom, false);
            g->setAxisRangeUserFixed(QwtPlot::yLeft, false);
            g->enableAxis(QwtPlot::xTop, true);
            g->enableAxis(QwtPlot::yRight, true);
            g->setTickLabelsOnAxis(QwtPlot::xTop, false);
            g->setTickLabelsOnAxis(QwtPlot::yRight, false);
            g->setAxisBackboneVisible(QwtPlot::xTop, true);
            g->setAxisBackboneVisible(QwtPlot::yRight, true);
            g->setXAxisTitle(QStringLiteral("Time (s)"));
            g->setYAxisTitle(QStringLiteral("Signal (a.u.)"));
            g->setTitle(QStringLiteral("Sample Title"));
            g->setCurvePen(0, QPen(Qt::black, 1.5));
            g->setCurvePen(1, QPen(Qt::darkRed, 1.5));
            if (Legend *leg = g->legend()) {
                leg->setText(QStringLiteral("\\l(1) Alpha\n\\l(2) Beta"));
                leg->setOrigin(QPoint(180, 120));
            }
            g->replot();
            pump221(60);

            qApp->setProperty("torigraph_noninteractive", QVariant());
            GraphMiniToolbar::setMiniToolbarEnabled(true);

            QwtPlotCanvas *cv = p->canvas();
            const QRect cr = cv->rect();

            // =========================================================================
            // 221a: 4-Edge Frame Hit-Testing & Axis Scale/Step/Width Card
            // =========================================================================
            {
                struct EdgeCase {
                    int axis;
                    QPoint pos;
                    const char *name;
                };
                const EdgeCase edges[4] = {
                    { QwtPlot::xBottom, QPoint(cr.center().x(), cr.bottom() - 1), "bottom" },
                    { QwtPlot::yLeft, QPoint(cr.left() + 1, cr.center().y()), "left" },
                    { QwtPlot::xTop, QPoint(cr.center().x(), cr.top() + 1), "top" },
                    { QwtPlot::yRight, QPoint(cr.right() - 1, cr.center().y()), "right" },
                };
                for (const EdgeCase &ec : edges) {
                    g->deselect();
                    bar->cancelScheduledAndHide();
                    pump221(20);
                    click221(cv, ec.pos);
                    pump221(20);
                    CHECK221(g->currentSelection().kind == Graph::GraphSelection::Axis
                                     && g->currentSelection().primaryId == ec.axis,
                             "a: clicking " << ec.name
                                            << " frame did not select Axis " << ec.axis
                                            << " (got kind=" << g->currentSelection().kind
                                            << " id=" << g->currentSelection().primaryId << ")");
                    QWidget *ov = g->selectionOverlayWidget();
                    CHECK221(ov && ov->isVisible() && ov->width() >= 4 && ov->height() >= 4,
                             "a: selection overlay invalid/hidden for " << ec.name << " frame");
                    if (ov && (ec.axis == QwtPlot::xBottom || ec.axis == QwtPlot::xTop)) {
                        CHECK221(ov->height() <= 16,
                                 "a: horizontal frame border overlay too tall on " << ec.name
                                         << " (height=" << ov->height() << " > 16)");
                    } else if (ov) {
                        CHECK221(ov->width() <= 16,
                                 "a: vertical frame border overlay too wide on " << ec.name
                                         << " (width=" << ov->width() << " > 16)");
                    }
                    const bool shown = showBar221(bar);
                    CHECK221(shown && bar->currentTarget() == GraphMiniToolbar::TargetAxis,
                             "a: mini toolbar did not show TargetAxis for " << ec.name << " frame");
                    if (shown) {
                        CHECK221(visibleChild221<QLabel>(bar, QStringLiteral("MiniTargetHeaderLabel"))
                                         != nullptr,
                                 "a: MiniTargetHeaderLabel missing on " << ec.name);
                        CHECK221(visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMinEdit"))
                                         != nullptr,
                                 "a: MiniAxisMinEdit missing on " << ec.name);
                        CHECK221(visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMaxEdit"))
                                         != nullptr,
                                 "a: MiniAxisMaxEdit missing on " << ec.name);
                        CHECK221(visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisStepEdit"))
                                         != nullptr,
                                 "a: MiniAxisStepEdit missing on " << ec.name);
                        CHECK221(visibleChild221<QToolButton>(bar,
                                                              QStringLiteral("MiniAxisFrameWidth"))
                                         != nullptr,
                                 "a: MiniAxisFrameWidth missing on " << ec.name);
                        auto *ticksIcoBtn = visibleChild221<QToolButton>(
                                bar, QStringLiteral("MiniAxisTicksInOutBtn"));
                        CHECK221(ticksIcoBtn != nullptr,
                                 "a: MiniAxisTicksInOutBtn missing on " << ec.name);
                        if (ticksIcoBtn && ec.axis == QwtPlot::xBottom) {
                            const QImage offImg = ticksIcoBtn->icon()
                                                          .pixmap(QSize(16, 16), QIcon::Normal,
                                                                  QIcon::Off)
                                                          .toImage();
                            const QImage onImg = ticksIcoBtn->icon()
                                                         .pixmap(QSize(16, 16), QIcon::Normal,
                                                                 QIcon::On)
                                                         .toImage();
                            CHECK221(!offImg.isNull() && !onImg.isNull() && offImg != onImg,
                                     "a: checked MiniAxisTicksInOutBtn icon matches unchecked "
                                     "(dark-on-blue bug)");
                        }
                        CHECK221(visibleChild221<QToolButton>(bar, QStringLiteral("MiniAxisLogBtn"))
                                         != nullptr,
                                 "a: MiniAxisLogBtn missing on " << ec.name);
                    }
                }

                // Top mirror frame edits xBottom Min/Max/Step and syncs xTop mirror scale.
                CHECK221(p->isMirrorOppositeAxis(QwtPlot::xBottom, QwtPlot::xTop),
                         "a: expected xTop to mirror xBottom in Box-Inward plot");
                click221(cv, QPoint(cr.center().x(), cr.top() + 1));
                pump221(20);
                CHECK221(showBar221(bar) && bar->currentTarget() == GraphMiniToolbar::TargetAxis,
                         "a: top mirror click did not show TargetAxis");

                auto *minEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMinEdit"));
                auto *maxEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMaxEdit"));
                auto *stepEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisStepEdit"));
                const double prevLo = p->axisScaleDiv(QwtPlot::xBottom)->lowerBound();
                const double prevHi = p->axisScaleDiv(QwtPlot::xBottom)->upperBound();
                const bool prevFixed = g->isAxisRangeUserFixed(QwtPlot::xBottom);
                const int undoBefore = ml->undoStack()->index();
                if (minEd && maxEd && stepEd) {
                    focusInlineEdit221(minEd);
                    minEd->setText(QStringLiteral("2"));
                    maxEd->setText(QStringLiteral("12"));
                    stepEd->setText(QStringLiteral("2"));
                    key221(stepEd, Qt::Key_Return);
                    pump221(40);
                    CHECK221(near221(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound(), 2.0)
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->upperBound(),
                                                12.0)
                                     && near221(g->axisStep(QwtPlot::xBottom), 2.0),
                             "a: top mirror edit did not update xBottom scale/step");
                    CHECK221(near221(p->axisScaleDiv(QwtPlot::xTop)->lowerBound(), 2.0)
                                     && near221(p->axisScaleDiv(QwtPlot::xTop)->upperBound(), 12.0),
                             "a: xTop mirror scale did not sync with xBottom");
                    CHECK221(g->isAxisRangeUserFixed(QwtPlot::xBottom),
                             "a: scale edit did not mark xBottom range user-fixed");
                    CHECK221(ml->undoStack()->index() == undoBefore + 1,
                             "a: expected single Undo step for scale edit");

                    // Undo restores exact previous scale & user-fixed state; Redo re-applies.
                    ml->undoStack()->undo();
                    pump221(40);
                    g = ml->activeGraph();
                    p = g->plotWidget();
                    CHECK221(near221(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound(), prevLo)
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->upperBound(),
                                                prevHi)
                                     && g->isAxisRangeUserFixed(QwtPlot::xBottom) == prevFixed,
                             "a: Undo did not restore previous scale and user-fixed state");
                    ml->undoStack()->redo();
                    pump221(40);
                    g = ml->activeGraph();
                    p = g->plotWidget();
                    CHECK221(near221(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound(), 2.0)
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->upperBound(),
                                                12.0)
                                     && g->isAxisRangeUserFixed(QwtPlot::xBottom),
                             "a: Redo did not restore edited scale and user-fixed state");
                }

                // ScaleDraw::divideByFactor() (1000.0): displays divided values, commits raw * 1000.
                g->setScale(QwtPlot::xBottom, 0.0, 10000.0, 2000.0, 5, 5, 0, false);
                g->setTickLabelTransform(QwtPlot::xBottom, 1000.0, QString(), QString());
                g->replot();
                pump221(40);
                cv = p->canvas();
                click221(cv, QPoint(cv->rect().center().x(), cv->rect().bottom() - 1));
                pump221(20);
                CHECK221(showBar221(bar), "a: failed to reopen xBottom bar for divideByFactor");
                minEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMinEdit"));
                maxEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMaxEdit"));
                stepEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisStepEdit"));
                if (minEd && maxEd && stepEd) {
                    bool ok1 = false, ok2 = false, ok3 = false;
                    const double dMin = parseDouble221(minEd->text(), &ok1);
                    const double dMax = parseDouble221(maxEd->text(), &ok2);
                    const double dStep = parseDouble221(stepEd->text(), &ok3);
                    CHECK221(ok1 && ok2 && ok3 && near221(dMin, 0.0) && near221(dMax, 10.0)
                                     && near221(dStep, 2.0),
                             "a: divideByFactor(1000) did not show divided values (got '"
                                     << minEd->text().toStdString() << "', '"
                                     << maxEd->text().toStdString() << "', '"
                                     << stepEd->text().toStdString() << "')");
                    focusInlineEdit221(minEd);
                    minEd->setText(QStringLiteral("1"));
                    maxEd->setText(QStringLiteral("5"));
                    stepEd->setText(QStringLiteral("1"));
                    key221(stepEd, Qt::Key_Return);
                    pump221(40);
                    CHECK221(near221(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound(), 1000.0)
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->upperBound(),
                                                5000.0)
                                     && near221(g->axisStep(QwtPlot::xBottom), 1000.0),
                             "a: divideByFactor(1000) did not commit raw entered * 1000 values");
                }
                g->setTickLabelTransform(QwtPlot::xBottom, 1.0, QString(), QString());
                g->replot();
                pump221(30);

                // Invalid inputs: Min == Max, "abc", and negative on Log10 set miniInvalid without mutating.
                click221(cv, QPoint(cv->rect().center().x(), cv->rect().bottom() - 1));
                pump221(20);
                showBar221(bar);
                minEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMinEdit"));
                maxEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMaxEdit"));
                if (minEd && maxEd) {
                    const double savedLo = p->axisScaleDiv(QwtPlot::xBottom)->lowerBound();
                    const double savedHi = p->axisScaleDiv(QwtPlot::xBottom)->upperBound();
                    minEd->setText(QStringLiteral("3"));
                    maxEd->setText(QStringLiteral("3"));
                    key221(maxEd, Qt::Key_Return);
                    pump221(25);
                    CHECK221((minEd->property("miniInvalid").toBool()
                              || maxEd->property("miniInvalid").toBool())
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound(),
                                                savedLo)
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->upperBound(),
                                                savedHi),
                             "a: Min==Max did not set miniInvalid or mutated axis bounds");

                    minEd->setText(QStringLiteral("abc"));
                    maxEd->setText(QStringLiteral("8"));
                    key221(minEd, Qt::Key_Return);
                    pump221(25);
                    CHECK221(minEd->property("miniInvalid").toBool()
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound(),
                                                savedLo)
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->upperBound(),
                                                savedHi),
                             "a: non-numeric 'abc' did not set miniInvalid or mutated axis bounds");
                }

                g->setScale(QwtPlot::xBottom, 1.0, 100.0, 0.0, 5, 5, 1, false);
                g->replot();
                pump221(30);
                CHECK221(Plot::isLog10ScaleEngine(p->axisScaleEngine(QwtPlot::xBottom)),
                         "a: failed to switch xBottom to Log10");
                click221(cv, QPoint(cv->rect().center().x(), cv->rect().bottom() - 1));
                pump221(20);
                showBar221(bar);
                minEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMinEdit"));
                maxEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMaxEdit"));
                if (minEd && maxEd) {
                    const double logLo = p->axisScaleDiv(QwtPlot::xBottom)->lowerBound();
                    const double logHi = p->axisScaleDiv(QwtPlot::xBottom)->upperBound();
                    minEd->setText(QStringLiteral("-5"));
                    maxEd->setText(QStringLiteral("100"));
                    key221(minEd, Qt::Key_Return);
                    pump221(25);
                    CHECK221(minEd->property("miniInvalid").toBool()
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound(),
                                                logLo)
                                     && near221(p->axisScaleDiv(QwtPlot::xBottom)->upperBound(),
                                                logHi),
                             "a: negative Log10 min did not set miniInvalid or mutated bounds");
                }

                // Restore linear scale and verify dirty inline Min edit flushes on sibling action.
                g->setScale(QwtPlot::xBottom, 0.0, 10.0, 2.0, 5, 5, 0, false);
                const int origMajTick = p->getMajorTicksType().at(QwtPlot::xBottom);
                const int origMinTick = p->getMinorTicksType().at(QwtPlot::xBottom);
                p->setMajorTicksType(QwtPlot::xBottom, ScaleDraw::In);
                p->setMinorTicksType(QwtPlot::xBottom, ScaleDraw::In);
                g->replot();
                pump221(30);
                cv = p->canvas();
                click221(cv, QPoint(cv->rect().center().x(), cv->rect().bottom() - 1));
                pump221(20);
                if (showBar221(bar)) {
                    auto *dirtyMin = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMinEdit"));
                    auto *ticksBtn = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniAxisTicksInOutBtn"));
                    CHECK221(dirtyMin != nullptr && ticksBtn != nullptr,
                             "a: missing MiniAxisMinEdit or MiniAxisTicksInOutBtn for flush test");
                    if (dirtyMin && ticksBtn) {
                        focusInlineEdit221(dirtyMin);
                        dirtyMin->setText(QStringLiteral("1"));
                        ticksBtn->click();
                        pump221(35);
                        CHECK221(near221(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound(), 1.0),
                                 "a: dirty MiniAxisMinEdit was not flushed by MiniAxisTicksInOutBtn");
                        CHECK221(p->getMajorTicksType().at(QwtPlot::xBottom) == ScaleDraw::Out,
                                 "a: MiniAxisTicksInOutBtn did not toggle In -> Out");
                        if (auto *afterTicksBtn = visibleChild221<QToolButton>(
                                    bar, QStringLiteral("MiniAxisTicksInOutBtn"))) {
                            CHECK221(afterTicksBtn->text().contains(QLatin1String("Outward"))
                                             || afterTicksBtn->text().contains(QStringLiteral("外向")),
                                     "a: MiniAxisTicksInOutBtn label stayed Inward when Out (got '"
                                             << afterTicksBtn->text().toStdString() << "')");
                        }
                    }
                    // Verify ScaleDraw::Both is treated as inward and toggles to Out.
                    p->setMajorTicksType(QwtPlot::xBottom, ScaleDraw::Both);
                    p->setMinorTicksType(QwtPlot::xBottom, ScaleDraw::Both);
                    g->replot();
                    pump221(20);
                    click221(cv, QPoint(cv->rect().center().x(), cv->rect().bottom() - 1));
                    pump221(20);
                    if (showBar221(bar)) {
                        if (auto *ticksBtn2 = visibleChild221<QToolButton>(
                                    bar, QStringLiteral("MiniAxisTicksInOutBtn"))) {
                            ticksBtn2->click();
                            pump221(30);
                            CHECK221(p->getMajorTicksType().at(QwtPlot::xBottom) == ScaleDraw::Out,
                                     "a: MiniAxisTicksInOutBtn did not toggle Both -> Out");
                        }
                    }
                }
                // Round 2: invalid Min="abc" + valid Max="20" + sibling click must abort without wiping miniInvalid.
                p->setMajorTicksType(QwtPlot::xBottom, ScaleDraw::In);
                p->setMinorTicksType(QwtPlot::xBottom, ScaleDraw::In);
                g->setScale(QwtPlot::xBottom, 0.0, 10.0, 2.0, 5, 5, 0, false);
                g->replot();
                pump221(25);
                cv = p->canvas();
                click221(cv, QPoint(cv->rect().center().x(), cv->rect().bottom() - 1));
                pump221(20);
                if (showBar221(bar)) {
                    auto *invMin = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMinEdit"));
                    auto *invMax = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMaxEdit"));
                    auto *ticksBtnInv = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniAxisTicksInOutBtn"));
                    CHECK221(invMin && invMax && ticksBtnInv,
                             "a: missing edits/ticksBtn for invalid sibling-flush check");
                    if (invMin && invMax && ticksBtnInv) {
                        focusInlineEdit221(invMin);
                        invMin->setText(QStringLiteral("abc"));
                        invMax->setText(QStringLiteral("20"));
                        ticksBtnInv->click();
                        pump221(30);
                        CHECK221(invMin->property("miniInvalid").toBool()
                                         && near221(p->axisScaleDiv(QwtPlot::xBottom)->upperBound(),
                                                    10.0)
                                         && p->getMajorTicksType().at(QwtPlot::xBottom)
                                                 == ScaleDraw::In,
                                 "a: sibling click wiped miniInvalid or mutated scale/ticks on invalid Min");
                    }
                }

                // Round 2: tiny scale (0..1e-12 -> 0..2e-12, step=5e-13) must commit cleanly.
                g->setScale(QwtPlot::xBottom, 0.0, 1e-12, 5e-13, 5, 5, 0, false);
                g->replot();
                pump221(25);
                cv = p->canvas();
                click221(cv, QPoint(cv->rect().center().x(), cv->rect().bottom() - 1));
                pump221(20);
                if (showBar221(bar)) {
                    auto *tinyMax = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniAxisMaxEdit"));
                    CHECK221(tinyMax != nullptr, "a: MiniAxisMaxEdit missing for tiny-scale test");
                    if (tinyMax) {
                        focusInlineEdit221(tinyMax);
                        tinyMax->setText(QStringLiteral("2e-12"));
                        key221(tinyMax, Qt::Key_Return);
                        pump221(30);
                        CHECK221(std::fabs(p->axisScaleDiv(QwtPlot::xBottom)->upperBound() - 2e-12)
                                         < 1e-20,
                                 "a: tiny-scale Max edit 2e-12 was ignored (got "
                                         << p->axisScaleDiv(QwtPlot::xBottom)->upperBound() << ")");
                    }
                }

                // Round 4: dirty Log10 xBottom (-5) MUST NOT corrupt Linear yLeft on fast retarget
                // while d_keyboard_mode && d_activating is still active (< 400 ms).
                const double savedYLo = p->axisScaleDiv(QwtPlot::yLeft)->lowerBound();
                const double savedYHi = p->axisScaleDiv(QwtPlot::yLeft)->upperBound();
                g->setScale(QwtPlot::xBottom, 1.0, 100.0, 0.0, 5, 5, 1, false);
                g->replot();
                pump221(20);
                bar->popupForAxis(g, QwtPlot::xBottom,
                                  p->canvas()->mapToGlobal(QPoint(cv->rect().center().x(),
                                                                  cv->rect().bottom() - 1)),
                                  false);
                if (showBar221(bar)) {
                    if (auto *logMin = visibleChild221<QLineEdit>(
                                bar, QStringLiteral("MiniAxisMinEdit"))) {
                        focusInlineEdit221(logMin);
                        logMin->setText(QStringLiteral("-5"));
                        bar->popupForAxis(g, QwtPlot::yLeft,
                                          p->canvas()->mapToGlobal(QPoint(cv->rect().left() + 2,
                                                                          cv->rect().center().y())),
                                          false);
                        showBar221(bar);
                        CHECK221(near221(p->axisScaleDiv(QwtPlot::yLeft)->lowerBound(), savedYLo)
                                         && near221(p->axisScaleDiv(QwtPlot::yLeft)->upperBound(),
                                                    savedYHi),
                                 "a: dirty Log10 xBottom edit leaked onto Linear yLeft (got "
                                         << p->axisScaleDiv(QwtPlot::yLeft)->lowerBound() << ".."
                                         << p->axisScaleDiv(QwtPlot::yLeft)->upperBound() << ")");
                    }
                }

                p->setMajorTicksType(QwtPlot::xBottom, origMajTick);
                p->setMinorTicksType(QwtPlot::xBottom, origMinTick);
                g->setScale(QwtPlot::xBottom, 0.0, 10.0, 2.0, 5, 5, 0, false);
                g->replot();
                pump221(30);
            }

            // =========================================================================
            // 221b: Tick Numbers Click & Typography
            // =========================================================================
            {
                QFont baseTick = g->axisFont(QwtPlot::xBottom);
                baseTick.setPointSizeF(12.0);
                baseTick.setBold(false);
                baseTick.setItalic(false);
                for (int a = 0; a < QwtPlot::axisCnt; ++a)
                    g->setAxisFont(a, baseTick);
                g->replot();
                pump221(40);

                QwtScaleWidget *xScale = p->axisWidget(QwtPlot::xBottom);
                const QPoint tickPt = tickNumbersPoint221(g, xScale);
                CHECK221(g->scalePicker->classifyScaleHit(xScale, tickPt)
                                 == ScalePicker::AxisHitPart::TickNumbers,
                         "b: computed tick point did not hit TickNumbers zone");
                click221(xScale, tickPt);
                pump221(20);
                CHECK221(showBar221(bar) && bar->currentTarget() == GraphMiniToolbar::TargetAxis
                                 && bar->isEmphasizingTickText(),
                         "b: clicking tick numbers did not set isEmphasizingTickText() == true");
                {
                    QWidget *tickOv = g->selectionOverlayWidget();
                    CHECK221(tickOv && tickOv->isVisible() && tickOv->height() > 16,
                             "b: tick-number overlay should cover full scaleRect (height="
                                     << (tickOv ? tickOv->height() : 0) << " <= 16)");
                }
                // Round 2: frame-border selection followed by Inspector axis switch clears frameOnly.
                if (dock) {
                    click221(cv, QPoint(cv->rect().center().x(), cv->rect().bottom() - 1));
                    pump221(20);
                    CHECK221(g->property("_tg_axis_sel_frame_only").toBool(),
                             "b: expected _tg_axis_sel_frame_only=true after bottom border click");
                    QToolButton *leftBtn = nullptr;
                    for (QToolButton *tb : dock->findChildren<QToolButton *>(
                                 QStringLiteral("InspectorAxisPillBtn"))) {
                        if (tb->text().contains(QLatin1String("Left"), Qt::CaseInsensitive)
                            || tb->text().contains(QStringLiteral("左Y"))) {
                            leftBtn = tb;
                            break;
                        }
                    }
                    CHECK221(leftBtn != nullptr, "b: Inspector Left Y axis button missing");
                    if (leftBtn) {
                        leftBtn->click();
                        pump221(25);
                        QWidget *yOv = g->selectionOverlayWidget();
                        CHECK221(!g->property("_tg_axis_sel_frame_only").toBool() && yOv
                                         && yOv->isVisible() && yOv->width() > 16,
                                 "b: Inspector axis switch leaked _tg_axis_sel_frame_only or "
                                 "overlay width="
                                         << (yOv ? yOv->width() : 0));
                    }
                    // Restore xBottom tick-numbers selection for subsequent typography checks.
                    click221(xScale, tickPt);
                    pump221(20);
                    CHECK221(showBar221(bar) && bar->currentTarget() == GraphMiniToolbar::TargetAxis
                                     && bar->isEmphasizingTickText(),
                             "b: failed to restore xBottom tick-numbers bar");
                }
                CHECK221(visibleChild221<QToolButton>(bar, QStringLiteral("MiniAxisFontFamilyBtn"))
                                 != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniAxisTickBoldBtn"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniAxisTickItalicBtn"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniAxisTextColor"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniAxisFontSize"))
                                         != nullptr,
                         "b: tick typography controls missing");
                {
                    auto *famBtn221 = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniAxisFontFamilyBtn"));
                    auto *bBtn221 = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniAxisTickBoldBtn"));
                    auto *iBtn221 = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniAxisTickItalicBtn"));
                    for (QToolButton *tb : { famBtn221, bBtn221, iBtn221 }) {
                        if (!tb)
                            continue;
                        const QString tip = tb->toolTip();
                        CHECK221(tip.contains(QStringLiteral("tick numbers"), Qt::CaseInsensitive),
                                 "b: axis font/style tooltip omits 'tick numbers': "
                                         << tip.toStdString());
                        CHECK221(!tip.contains(QStringLiteral("(all 4 axes (")),
                                 "b: axis font/style tooltip has nested parens: "
                                         << tip.toStdString());
                    }
                    auto *moreBtn221 = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniMoreActions"));
                    CHECK221(moreBtn221 != nullptr, "b: MiniMoreActions missing on TargetAxis");
                    if (moreBtn221) {
                        bool sawMenu221 = false;
                        bool firstIsReverse = false;
                        bool sawCheckedOpp = false;
                        bool oppIconLightSurface = false;
                        bool oppHasDarkPixel = false;
                        QTimer::singleShot(0, qApp, [&]() {
                            if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                                sawMenu221 = true;
                                if (!menu->actions().isEmpty()) {
                                    firstIsReverse = menu->actions().first()->text().contains(
                                            QStringLiteral("Reverse Axis"), Qt::CaseInsensitive);
                                }
                                for (QAction *act : menu->actions()) {
                                    if (act->isCheckable() && act->isChecked()
                                        && act->text().contains(QStringLiteral("Opposite Axis"),
                                                                Qt::CaseInsensitive)) {
                                        sawCheckedOpp = true;
                                        const QImage offImg = act->icon()
                                                .pixmap(QSize(16, 16), QIcon::Normal, QIcon::Off)
                                                .toImage();
                                        const QImage onImg = act->icon()
                                                .pixmap(QSize(16, 16), QIcon::Normal, QIcon::On)
                                                .toImage();
                                        oppIconLightSurface = (!offImg.isNull() && offImg == onImg);
                                        for (int yy = 0; yy < onImg.height(); ++yy) {
                                            for (int xx = 0; xx < onImg.width(); ++xx) {
                                                const QColor c = onImg.pixelColor(xx, yy);
                                                if (c.alpha() > 160 && c.lightness() < 120) {
                                                    oppHasDarkPixel = true;
                                                    break;
                                                }
                                            }
                                            if (oppHasDarkPixel)
                                                break;
                                        }
                                    }
                                }
                                menu->close();
                            }
                        });
                        moreBtn221->click();
                        pump221(20);
                        CHECK221(sawMenu221 && firstIsReverse,
                                 "b: More menu must keep Reverse Axis as first action (Suite 125)");
                        CHECK221(sawCheckedOpp && oppIconLightSurface && oppHasDarkPixel,
                                 "b: checked Opposite Axis menu icon must use dark-on-light Off pixmap"
                                 " (saw=" << sawCheckedOpp << " eq=" << oppIconLightSurface
                                 << " dark=" << oppHasDarkPixel << ")");
                    }
                }

                QCheckBox *lockAll = dock
                        ? dock->findChild<QCheckBox *>(QStringLiteral("InspectorLockAllAxesFont"))
                        : nullptr;
                CHECK221(lockAll != nullptr, "b: InspectorLockAllAxesFont checkbox missing");
                if (lockAll)
                    lockAll->setChecked(true);
                pump221(20);

                const QRect frame0 = MultiLayer::layerFrameRect(g);
                auto *boldBtn = visibleChild221<QToolButton>(bar,
                                                             QStringLiteral("MiniAxisTickBoldBtn"));
                auto *italicBtn = visibleChild221<QToolButton>(
                        bar, QStringLiteral("MiniAxisTickItalicBtn"));
                if (boldBtn) {
                    const int undo0 = ml->undoStack()->index();
                    boldBtn->click();
                    pump221(30);
                    CHECK221(g->axisFont(QwtPlot::xBottom).bold()
                                     && g->axisFont(QwtPlot::yLeft).bold(),
                             "b: Bold with lock-all did not apply to both xBottom and yLeft");
                    CHECK221(MultiLayer::layerFrameRect(g) == frame0,
                             "b: Bold toggle moved layerFrameRect");
                    CHECK221(ml->undoStack()->index() == undo0 + 1,
                             "b: Bold toggle did not push 1 Undo step");
                    ml->undoStack()->undo();
                    pump221(30);
                    g = ml->activeGraph();
                    p = g->plotWidget();
                    CHECK221(!g->axisFont(QwtPlot::xBottom).bold()
                                     && !g->axisFont(QwtPlot::yLeft).bold(),
                             "b: Undo did not revert tick Bold");
                    ml->undoStack()->redo();
                    pump221(30);
                    g = ml->activeGraph();
                    p = g->plotWidget();
                    CHECK221(g->axisFont(QwtPlot::xBottom).bold()
                                     && g->axisFont(QwtPlot::yLeft).bold(),
                             "b: Redo did not restore tick Bold");
                }

                // Re-open bar on tick numbers after Undo/Redo.
                xScale = p->axisWidget(QwtPlot::xBottom);
                click221(xScale, tickNumbersPoint221(g, xScale));
                showBar221(bar);
                italicBtn = visibleChild221<QToolButton>(bar,
                                                         QStringLiteral("MiniAxisTickItalicBtn"));
                if (italicBtn) {
                    italicBtn->click();
                    pump221(30);
                    CHECK221(g->axisFont(QwtPlot::xBottom).italic()
                                     && g->axisFont(QwtPlot::yLeft).italic(),
                             "b: Italic with lock-all did not apply to both xBottom and yLeft");
                    CHECK221(MultiLayer::layerFrameRect(g) == frame0,
                             "b: Italic toggle moved layerFrameRect");
                }

                const double ptBeforeAll = g->axisFont(QwtPlot::xBottom).pointSizeF();
                QMetaObject::invokeMethod(bar, "onAxisFontInc", Qt::DirectConnection);
                pump221(30);
                CHECK221(g->axisFont(QwtPlot::xBottom).pointSizeF() > ptBeforeAll + 0.1
                                 && g->axisFont(QwtPlot::yLeft).pointSizeF() > ptBeforeAll + 0.1,
                         "b: font size inc with lock-all did not update all axes");
                CHECK221(MultiLayer::layerFrameRect(g) == frame0,
                         "b: font size inc with lock-all moved layerFrameRect");

                if (lockAll) {
                    lockAll->setChecked(false);
                    pump221(20);
                    const double xBefore = g->axisFont(QwtPlot::xBottom).pointSizeF();
                    const double yBefore = g->axisFont(QwtPlot::yLeft).pointSizeF();
                    QMetaObject::invokeMethod(bar, "onAxisFontInc", Qt::DirectConnection);
                    pump221(30);
                    CHECK221(g->axisFont(QwtPlot::xBottom).pointSizeF() > xBefore + 0.1
                                     && near221(g->axisFont(QwtPlot::yLeft).pointSizeF(), yBefore),
                             "b: font size inc with lock-all unchecked did not stay single-axis");
                    CHECK221(MultiLayer::layerFrameRect(g) == frame0,
                             "b: single-axis font size inc moved layerFrameRect");
                    lockAll->setChecked(true);
                }
            }

            // =========================================================================
            // 221c: 1-Click Unified Label Card (Axis Title, Plot Title, Legend Row 2, Note)
            // =========================================================================
            {
                const QRect frame0 = MultiLayer::layerFrameRect(g);

                // 1) Axis label (xBottom title)
                QwtScaleWidget *xScale = p->axisWidget(QwtPlot::xBottom);
                const QRect xTitleRect = g->scalePicker->titleRect(xScale);
                CHECK221(!xTitleRect.isEmpty(), "c: xBottom titleRect empty");
                click221(xScale, xTitleRect.center());
                pump221(20);
                CHECK221(showBar221(bar)
                                 && bar->currentTarget() == GraphMiniToolbar::TargetAxisTitle,
                         "c: clicking xBottom title did not show TargetAxisTitle");
                CHECK221(visibleChild221<QLineEdit>(bar, QStringLiteral("MiniTitleInlineEdit"))
                                 != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniTitleSubscript"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniTitleSuperscript"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniTitleGreekBtn"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(bar,
                                                                 QStringLiteral("MiniTitleEdit"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniTitleFontFamilyBtn"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniTitleFontSize"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(bar,
                                                                 QStringLiteral("MiniTitleBoldBtn"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniTitleItalicBtn"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniTitleTextColor"))
                                         != nullptr
                                 && visibleChild221<QToolButton>(
                                            bar, QStringLiteral("MiniTitleDetails"))
                                         != nullptr,
                         "c: unified axis-title label card controls missing");

                auto *tEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniTitleInlineEdit"));
                const QString origXTitle = g->axisTitle(QwtPlot::xBottom);
                if (tEd) {
                    focusInlineEdit221(tEd);
                    tEd->setText(QStringLiteral("Flow Rate"));
                    key221(tEd, Qt::Key_Return);
                    pump221(30);
                    CHECK221(g->axisTitle(QwtPlot::xBottom) == QStringLiteral("Flow Rate"),
                             "c: inline axis title edit did not commit");
                    ml->undoStack()->undo();
                    pump221(30);
                    g = ml->activeGraph();
                    p = g->plotWidget();
                    CHECK221(g->axisTitle(QwtPlot::xBottom) == origXTitle,
                             "c: Undo did not restore axis title");
                    ml->undoStack()->redo();
                    pump221(30);
                    g = ml->activeGraph();
                    p = g->plotWidget();

                    // Re-open and test focused/selected in-place x2 toggle.
                    xScale = p->axisWidget(QwtPlot::xBottom);
                    click221(xScale, g->scalePicker->titleRect(xScale).center());
                    showBar221(bar);
                    tEd = visibleChild221<QLineEdit>(bar, QStringLiteral("MiniTitleInlineEdit"));
                    auto *tSub = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniTitleSubscript"));
                    if (tEd && tSub) {
                        focusInlineEdit221(tEd);
                        tEd->setText(QStringLiteral("H2O"));
                        tEd->setSelection(1, 1);
                        tSub->click();
                        pump221(30);
                        CHECK221(g->axisTitle(QwtPlot::xBottom) == QStringLiteral("H<sub>2</sub>O"),
                                 "c: in-place axis title subscript failed (got '"
                                         << g->axisTitle(QwtPlot::xBottom).toStdString() << "')");
                    }
                    CHECK221(MultiLayer::layerFrameRect(g) == frame0,
                             "c: axis title edit moved layerFrameRect");
                }

                // 2) Graph title (PlotTitle)
                QwtTextLabel *titleLbl = p->titleLabel();
                CHECK221(titleLbl != nullptr, "c: Plot titleLabel missing");
                if (titleLbl) {
                    click221(titleLbl, titleLbl->rect().center());
                    pump221(20);
                    CHECK221(showBar221(bar)
                                     && bar->currentTarget() == GraphMiniToolbar::TargetGraphTitle,
                             "c: clicking PlotTitle did not show TargetGraphTitle");
                    auto *ptEd = visibleChild221<QLineEdit>(bar,
                                                            QStringLiteral("MiniTitleInlineEdit"));
                    auto *ptSup = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniTitleSuperscript"));
                    auto *ptBold = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniTitleBoldBtn"));
                    const QString origTitle = p->title().text();
                    if (ptEd && ptSup) {
                        focusInlineEdit221(ptEd);
                        ptEd->setText(QStringLiteral("E=mc2"));
                        ptEd->setSelection(4, 1);
                        ptSup->click();
                        pump221(30);
                        CHECK221(p->title().text() == QStringLiteral("E=mc<sup>2</sup>"),
                                 "c: in-place plot title superscript failed (got '"
                                         << p->title().text().toStdString() << "')");
                        if (ptBold) {
                            ptBold->click();
                            pump221(25);
                        }
                        CHECK221(MultiLayer::layerFrameRect(g) == frame0,
                                 "c: plot title edit/bold moved layerFrameRect");
                        ml->undoStack()->undo();
                        pump221(30);
                        g = ml->activeGraph();
                        p = g->plotWidget();
                        ml->undoStack()->undo();
                        pump221(30);
                        g = ml->activeGraph();
                        p = g->plotWidget();
                        CHECK221(p->title().text() == origTitle,
                                 "c: Undo did not restore graph title");
                    }
                }

                // 3) Multi-curve Legend row 2
                Legend *leg = g->legend();
                CHECK221(leg != nullptr, "c: primary Legend missing");
                if (leg) {
                    leg->setText(QStringLiteral("\\l(1) Alpha\n\\l(2) Beta"));
                    leg->setOrigin(QPoint(180, 120));
                    g->replot();
                    pump221(40);
                    cv = p->canvas();
                    const QPoint row2Pt = findLegendRowPoint221(leg, 1);
                    CHECK221(row2Pt.x() >= 0 && leg->itemIndexAt(row2Pt) == 1,
                             "c: could not locate legend row 2 inside legend rect");
                    click221(cv, row2Pt);
                    pump221(20);
                    CHECK221(showBar221(bar)
                                     && bar->currentTarget() == GraphMiniToolbar::TargetLegend
                                     && bar->currentLegendLineIndex() == 1,
                             "c: clicking legend row 2 did not open TargetLegend with lineIndex=1 "
                             "(got target="
                                     << bar->currentTarget()
                                     << " line=" << bar->currentLegendLineIndex() << ")");
                    CHECK221(visibleChild221<QToolButton>(bar,
                                                          QStringLiteral("MiniLegendRowPickBtn"))
                                     != nullptr
                                     && visibleChild221<QLineEdit>(
                                                bar, QStringLiteral("MiniLegendInlineEdit"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendSubscript"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendSuperscript"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendGreekBtn"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendEditLabels"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendFontFamilyBtn"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendFontFamilyBtn"))
                                                ->text()
                                                .contains(QChar(0x25BE))
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendRowPickBtn"))
                                                ->text()
                                                .contains(QChar(0x25BE))
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendFontSize"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendBoldBtn"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendItalicBtn"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendTextColor"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendBoxFrame"))
                                             != nullptr
                                     && visibleChild221<QToolButton>(
                                                bar, QStringLiteral("MiniLegendDetails"))
                                             != nullptr,
                             "c: unified legend label card controls missing");

                    auto *lEd = visibleChild221<QLineEdit>(bar,
                                                           QStringLiteral("MiniLegendInlineEdit"));
                    auto *lSub = visibleChild221<QToolButton>(
                            bar, QStringLiteral("MiniLegendSubscript"));
                    if (lEd && lSub) {
                        focusInlineEdit221(lEd);
                        lEd->setText(QStringLiteral("CO2"));
                        lEd->setSelection(2, 1);
                        lSub->click();
                        pump221(30);
                        const QStringList lines = g->legend()->text().split(QLatin1Char('\n'));
                        CHECK221(lines.size() == 2
                                         && lines[0] == QStringLiteral("\\l(1) Alpha")
                                         && (lines[1].startsWith(QStringLiteral("\\l(2)"))
                                             || lines[1].startsWith(QStringLiteral("\\c{2}")))
                                         && lines[1].contains(QStringLiteral("CO<sub>2</sub>")),
                                 "c: legend row 2 edit did not preserve row 1 / symbol token (got '"
                                         << g->legend()->text().toStdString() << "')");
                        CHECK221(MultiLayer::layerFrameRect(g) == frame0,
                                 "c: legend edit moved layerFrameRect");

                        // Unfocused fallback opens CanvasInlineTextEditor.
                        lEd->deselect();
                        lEd->clearFocus();
                        pump221(20);
                        QMetaObject::invokeMethod(bar, "onLegendToggleSubscript",
                                                  Qt::DirectConnection);
                        pump221(30);
                        CanvasInlineTextEditor *inEd = CanvasInlineTextEditor::activeEditor();
                        CHECK221(inEd != nullptr,
                                 "c: unfocused MiniLegendSubscript did not open "
                                 "CanvasInlineTextEditor");
                        if (inEd) {
                            if (QWidget *fw = inEd->findChild<QLineEdit *>())
                                key221(fw, Qt::Key_Escape);
                            else if (QWidget *te = inEd->findChild<QPlainTextEdit *>())
                                key221(te, Qt::Key_Escape);
                            else
                                inEd->close();
                            pump221(25);
                        }

                        // Undo/Redo restores legend text.
                        ml->undoStack()->undo();
                        pump221(30);
                        g = ml->activeGraph();
                        p = g->plotWidget();
                        CHECK221(g->legend()->text().contains(QStringLiteral("Beta")),
                                 "c: Undo did not restore legend row 2 text");
                    }

                    // Verify \p{2} legend prefix also syncs curveCustomLabel(1).
                    g->legend()->setText(QStringLiteral("\\p{1} AlphaP\n\\p{2} BetaP"));
                    g->legend()->setOrigin(QPoint(180, 120));
                    g->replot();
                    pump221(35);
                    cv = p->canvas();
                    const QPoint row2PtP = findLegendRowPoint221(g->legend(), 1);
                    CHECK221(row2PtP.x() >= 0 && g->legend()->itemIndexAt(row2PtP) == 1,
                             "c: could not locate legend row 2 for \\p{2} check");
                    click221(cv, row2PtP);
                    pump221(20);
                    const bool pShown = showBar221(bar)
                            && bar->currentTarget() == GraphMiniToolbar::TargetLegend;
                    auto *pEd = pShown
                            ? visibleChild221<QLineEdit>(bar, QStringLiteral("MiniLegendInlineEdit"))
                            : nullptr;
                    CHECK221(pShown && pEd != nullptr,
                             "c: clicking \\p{2} legend row did not open TargetLegend inline edit");
                    if (pEd) {
                        focusInlineEdit221(pEd);
                        pEd->setText(QStringLiteral("GammaP2"));
                        key221(pEd, Qt::Key_Return);
                        pump221(30);
                        CHECK221(g->curveCustomLabel(1) == QStringLiteral("GammaP2"),
                                 "c: \\p{2} legend edit did not sync curveCustomLabel(1) "
                                 "(got '"
                                         << g->curveCustomLabel(1).toStdString() << "')");
                    }

                    // Round 2: header + \p{1} skips header line, and onLegendPickFontSize flushes dirty edit.
                    g->legend()->setText(
                            QStringLiteral("Header Title\n\\p{1} CurveAlphaP\n\\p{2} CurveBetaP"));
                    g->legend()->setOrigin(QPoint(180, 120));
                    g->replot();
                    pump221(30);
                    bar->popupForLegend(g, g->legend(),
                                        p->canvas()->mapToGlobal(g->legend()->rect().center()), -1);
                    const bool hdrShown = showBar221(bar)
                            && bar->currentTarget() == GraphMiniToolbar::TargetLegend;
                    auto *hdrEd = hdrShown
                            ? visibleChild221<QLineEdit>(bar, QStringLiteral("MiniLegendInlineEdit"))
                            : nullptr;
                    CHECK221(hdrShown && hdrEd != nullptr
                                     && hdrEd->text() == QStringLiteral("CurveAlphaP"),
                             "c: \\p{1} legend default line did not skip Header Title "
                             "(line=" << bar->currentLegendLineIndex()
                             << " text='" << (hdrEd ? hdrEd->text().toStdString() : "") << "')");
                    if (hdrEd) {
                        focusInlineEdit221(hdrEd);
                        hdrEd->setText(QStringLiteral("FlushedAlphaP"));
                        const QVariant prevNI = qApp->property("torigraph_noninteractive");
                        qApp->setProperty("torigraph_noninteractive", true);
                        QMetaObject::invokeMethod(bar, "onLegendPickFontSize",
                                                  Qt::DirectConnection);
                        qApp->setProperty("torigraph_noninteractive", prevNI);
                        pump221(25);
                        CHECK221(g->legend()->text().contains(QStringLiteral("FlushedAlphaP"))
                                         && g->curveCustomLabel(0)
                                                 == QStringLiteral("FlushedAlphaP"),
                                 "c: onLegendPickFontSize did not flush dirty legend edit");
                    }
                    // Simulate Win32 async ApplicationDeactivate / WindowDeactivate / windowActivated(ml)
                    // arriving right after retargeting out of inline keyboard mode.
                    bar->popupForLegend(g, g->legend(),
                                        p->canvas()->mapToGlobal(g->legend()->rect().center()), 0);
                    if (showBar221(bar)) {
                        if (auto *reEd = visibleChild221<QLineEdit>(
                                    bar, QStringLiteral("MiniLegendInlineEdit"))) {
                            focusInlineEdit221(reEd);
                        }
                        bar->popupForLegend(g, g->legend(),
                                            p->canvas()->mapToGlobal(g->legend()->rect().center()),
                                            0);
                        const bool reopened = showBar221(bar);
                        QEvent appDeact(QEvent::ApplicationDeactivate);
                        QApplication::sendEvent(qApp, &appDeact);
                        QEvent winDeact(QEvent::WindowDeactivate);
                        QApplication::sendEvent(ml, &winDeact);
                        win->windowActivated(ml);
                        pump221(20);
                        CHECK221(reopened && !bar->isHidden(),
                                 "c: Win32 reactivation events dismissed GraphMiniToolbar");
                    }

                    // Round 4: pure %(1) placeholder resolves curveCustomLabel(0).
                    g->setCurveCustomLabel(0, QStringLiteral("CustomPlace1"));
                    g->legend()->setText(QStringLiteral("\\l(1) %(1)\n\\l(2) Beta"));
                    g->replot();
                    pump221(25);
                    bar->popupForLegend(g, g->legend(),
                                        p->canvas()->mapToGlobal(g->legend()->rect().center()), 0);
                    if (showBar221(bar)) {
                        auto *phEd = visibleChild221<QLineEdit>(
                                bar, QStringLiteral("MiniLegendInlineEdit"));
                        CHECK221(phEd && phEd->text() == QStringLiteral("CustomPlace1"),
                                 "c: pure %(1) did not resolve customLabel (got '"
                                         << (phEd ? phEd->text().toStdString() : "") << "')");
                    }
                    bar->cancelScheduledAndHide();
                    g->setCurveCustomLabel(0, QString());
                }

                // 4) Text Annotation
                {
                    Legend proto(p);
                    proto.setText(QStringLiteral("Note221"));
                    const long noteKey = g->insertTextMarker(&proto);
                    Legend *note = g->textMarker(noteKey);
                    CHECK221(note != nullptr, "c: failed to insert TextAnnotation");
                    if (note) {
                        note->setOrigin(QPoint(28, p->canvas()->height() - 48));
                        g->deselectMarker();
                        g->deselect();
                        g->replot();
                        pump221(40);
                        cv = p->canvas();
                        click221(cv, note->rect().center());
                        pump221(20);
                        CHECK221(showBar221(bar)
                                         && bar->currentTarget() == GraphMiniToolbar::TargetLegend,
                                 "c: clicking TextAnnotation did not open TargetLegend");
                        auto *nEd = visibleChild221<QLineEdit>(
                                bar, QStringLiteral("MiniLegendInlineEdit"));
                        if (nEd) {
                            focusInlineEdit221(nEd);
                            nEd->setText(QStringLiteral("UpdatedNote221"));
                            key221(nEd, Qt::Key_Return);
                            pump221(30);
                            Legend *after = g->textMarker(noteKey);
                            CHECK221(after && after->text() == QStringLiteral("UpdatedNote221"),
                                     "c: TextAnnotation inline edit did not commit");
                            ml->undoStack()->undo();
                            pump221(30);
                            g = ml->activeGraph();
                            p = g->plotWidget();
                            Legend *reverted = g->textMarker(noteKey);
                            CHECK221(reverted && reverted->text() == QStringLiteral("Note221"),
                                     "c: Undo did not restore TextAnnotation");
                        }
                    }
                }
            }

            // =========================================================================
            // 221d: Hover Highlight Non-Export & Lifecycle / Undo UAF Safety
            // =========================================================================
            {
                QwtPlotCanvas *cv = p->canvas();
                const QRect cRect = cv->rect();
                g->deselectMarker();
                g->deselect();
                g->clearHoverHighlight();
                bar->cancelScheduledAndHide();
                pump221(25);

                // Hover over frame edge, axis title, and graph title.
                moveMouse221(cv, QPoint(cRect.center().x(), cRect.bottom() - 1));
                pump221(20);
                CHECK221(g->hoverOverlayWidget() && g->hoverOverlayWidget()->isVisible(),
                         "d: hover overlay not shown over bottom frame edge");

                QwtScaleWidget *xScale = p->axisWidget(QwtPlot::xBottom);
                if (xScale && !g->scalePicker->titleRect(xScale).isEmpty()) {
                    moveMouse221(xScale, g->scalePicker->titleRect(xScale).center());
                    pump221(20);
                    CHECK221(g->hoverOverlayWidget() && g->hoverOverlayWidget()->isVisible(),
                             "d: hover overlay not shown over axis title");
                }

                if (QwtTextLabel *tl = p->titleLabel()) {
                    QEvent enterEv(QEvent::Enter);
                    QCoreApplication::sendEvent(tl, &enterEv);
                    pump221(20);
                    CHECK221(g->hoverOverlayWidget() && g->hoverOverlayWidget()->isVisible(),
                             "d: hover overlay not shown over graph title");
                }

                // Make selection overlay (yLeft) AND hover overlay (xBottom) visible simultaneously.
                click221(cv, QPoint(cRect.left() + 1, cRect.center().y()));
                moveMouse221(cv, QPoint(cRect.center().x(), cRect.bottom() - 1));
                pump221(25);
                CHECK221(g->selectionOverlayWidget() && g->selectionOverlayWidget()->isVisible()
                                 && g->hoverOverlayWidget() && g->hoverOverlayWidget()->isVisible(),
                         "d: expected both selection and hover overlays visible before export");

                QTemporaryDir tmpDir;
                CHECK221(tmpDir.isValid(), "d: temp dir creation failed");
                if (tmpDir.isValid()) {
                    const QString pngWithOv = tmpDir.filePath(QStringLiteral("with_overlay.png"));
                    const QString pngClean = tmpDir.filePath(QStringLiteral("clean.png"));
                    const QString svgWithOv = tmpDir.filePath(QStringLiteral("with_overlay.svg"));
                    QString err;
                    CHECK221(g->exportImageChecked(pngWithOv, -1, false, 150, &err),
                             "d: PNG export with overlays failed: " << err.toStdString());
                    CHECK221(g->exportSVGChecked(svgWithOv, &err),
                             "d: SVG export with overlays failed: " << err.toStdString());

                    g->deselect();
                    g->clearHoverHighlight();
                    pump221(20);
                    CHECK221(g->exportImageChecked(pngClean, -1, false, 150, &err),
                             "d: clean PNG export failed: " << err.toStdString());

                    const QImage imgOv(pngWithOv);
                    const QImage imgClean(pngClean);
                    CHECK221(!imgOv.isNull() && !imgClean.isNull() && imgOv.size() == imgClean.size(),
                             "d: exported PNGs null or mismatched sizes");
                    if (!imgOv.isNull() && !imgClean.isNull() && imgOv.size() == imgClean.size()) {
                        const QImage a = imgOv.convertToFormat(QImage::Format_ARGB32);
                        const QImage b = imgClean.convertToFormat(QImage::Format_ARGB32);
                        int diffPx = 0;
                        for (int y = 0; y < a.height(); ++y) {
                            const QRgb *ra = reinterpret_cast<const QRgb *>(a.constScanLine(y));
                            const QRgb *rb = reinterpret_cast<const QRgb *>(b.constScanLine(y));
                            for (int x = 0; x < a.width(); ++x) {
                                if (ra[x] != rb[x])
                                    ++diffPx;
                            }
                        }
                        CHECK221(diffPx == 0,
                                 "d: PNG export contaminated by hover/selection overlay ("
                                         << diffPx << " differing pixels)");
                    }

                    const QString svgText = QString::fromUtf8(suite59ReadAll(svgWithOv));
                    CHECK221(!svgText.isEmpty()
                                     && !svgText.contains(QStringLiteral("GraphHoverOverlay"))
                                     && !svgText.contains(QStringLiteral("#2563EB"),
                                                          Qt::CaseInsensitive),
                             "d: SVG export empty or contaminated by overlay stroke/widget");
                }

                // Keyboard focus reachability & hover/frame-only cleanup on non-pointer transitions.
                click221(cv, QPoint(cRect.center().x(), cRect.bottom() - 1));
                showBar221(bar);
                {
                    auto *minEd = visibleChild221<QLineEdit>(bar,
                                                             QStringLiteral("MiniAxisMinEdit"));
                    auto *maxEd = visibleChild221<QLineEdit>(bar,
                                                             QStringLiteral("MiniAxisMaxEdit"));
                    auto *stepEd = visibleChild221<QLineEdit>(bar,
                                                              QStringLiteral("MiniAxisStepEdit"));
                    CHECK221(minEd && maxEd && stepEd
                                     && minEd->focusPolicy() == Qt::StrongFocus
                                     && maxEd->focusPolicy() == Qt::StrongFocus
                                     && stepEd->focusPolicy() == Qt::StrongFocus,
                             "d: inline axis edits must use Qt::StrongFocus for Tab traversal");
                    CHECK221(bar->enterKeyboardFocus() && bar->focusWidget() == minEd,
                             "d: Alt+F10 enterKeyboardFocus should land on MiniAxisMinEdit");
                    bar->leaveKeyboardFocus(false);
                    pump221(20);
                }
                {
                    auto *hov = g->findChild<QWidget *>(QStringLiteral("GraphHoverOverlay"));
                    g->setProperty("_tg_axis_sel_frame_only", true);
                    g->setHoverHighlightRect(QRect(10, 10, 40, 20), false);
                    pump221(10);
                    CHECK221(hov && hov->isVisible(),
                             "d: GraphHoverOverlay did not show before selection switch");
                    g->setCurrentSelection(
                            Graph::GraphSelection { Graph::GraphSelection::Axis, QwtPlot::yLeft, -1 });
                    pump221(10);
                    CHECK221(hov && !hov->isVisible(),
                             "d: setCurrentSelection left stale GraphHoverOverlay visible");
                    CHECK221(!g->property("_tg_axis_sel_frame_only").toBool(),
                             "d: axis switch left stale _tg_axis_sel_frame_only=true");
                    g->setHoverHighlightRect(QRect(10, 10, 40, 20), false);
                    pump221(10);
                    g->deselect();
                    pump221(10);
                    CHECK221(hov && !hov->isVisible(),
                             "d: Graph::deselect left stale GraphHoverOverlay visible");
                }

                // Lifecycle / Undo UAF safety: dirty MiniAxisMinEdit + immediate Undo.
                click221(cv, QPoint(cRect.center().x(), cRect.bottom() - 1));
                showBar221(bar);
                if (auto *minEd = visibleChild221<QLineEdit>(bar,
                                                             QStringLiteral("MiniAxisMinEdit"))) {
                    focusInlineEdit221(minEd);
                    minEd->setText(QStringLiteral("99"));
                }
                if (ml->undoStack()->canUndo()) {
                    ml->undoStack()->undo();
                    pump221(35);
                }

                // Dirty MiniLegendInlineEdit + immediate MultiLayer delete.
                g = ml->activeGraph();
                if (g && g->legend()) {
                    bar->popupForLegend(g, g->legend(), QPoint(300, 300), 0);
                    showBar221(bar);
                    if (auto *lEd = visibleChild221<QLineEdit>(
                                bar, QStringLiteral("MiniLegendInlineEdit"))) {
                        focusInlineEdit221(lEd);
                        lEd->setText(QStringLiteral("DestroyMe"));
                    }
                }
                QPointer<MultiLayer> mlGuard(ml);
                ml->askOnCloseEvent(false);
                win->closeWindow(ml);
                ml = nullptr;
                g = nullptr;
                p = nullptr;
                pump221(30);
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                pump221(20);
                CHECK221(mlGuard.isNull() && bar->currentGraph() == nullptr,
                         "d: MultiLayer close/delete left dangling currentGraph() on mini toolbar");
            }
        }
    }
    QFile::remove(iniA);

    // =========================================================================
    // 221e: GUI 1.0.0 Default-Expanded Inspector, Side-by-Side Workspace,
    //       EN/JA Branding & Narrow 520px Wrap
    // =========================================================================
    const QString iniE = QDir::tempPath()
            + QStringLiteral("/torigraph_suite221e_%1.ini")
                      .arg(QCoreApplication::applicationPid());
    QFile::remove(iniE);
    {
        EnvGuard221 iniGuard("TORIGRAPH_SETTINGS_INI", iniE);
        AppOwner221 app(new ApplicationWindow(), 1280, 860);
        ApplicationWindow *w2 = app.win;
        w2->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        w2->switchToEnglish();
        pump221(60);

        GraphInspectorDock *dock2 = w2->graphInspectorDock();
        CHECK221(dock2 != nullptr, "e: GraphInspectorDock missing");

        Table *tbl = createTwoCurveTable221(w2, QStringLiteral("Tbl221e"));
        CHECK221(tbl != nullptr, "e: table creation failed");
        if (tbl && dock2) {
            w2->activateSubWindow(tbl);
            pump221(50);
            QWidget *bottomPane =
                    dock2->findChild<QWidget *>(QStringLiteral("InspectorBottomPane"));
            CHECK221(bottomPane != nullptr, "e: InspectorBottomPane widget missing");
            const bool bottomVisibleOnTable = bottomPane && bottomPane->isVisible();
            CHECK221(!bottomVisibleOnTable,
                     "e: bottom inspector pane should stay hidden when a Table is active");
            if (dock2->isVisible() && !dock2->isCollapsedRail()) {
                CHECK221(dock2->width() <= 240,
                         "e: dock width too wide for active Table (" << dock2->width()
                                                                     << " px > 240 px)");
            }

            MultiLayer *ml2 = w2->multilayerPlot(tbl,
                                                 QStringList() << QStringLiteral("Alpha")
                                                               << QStringLiteral("Beta"),
                                                 Graph::LineSymbols);
            pump221(80);
            CHECK221(ml2 != nullptr, "e: plotting from Table failed");
            if (ml2) {
                const bool bottomVisibleOnGraph = bottomPane && bottomPane->isVisible();
                CHECK221(bottomVisibleOnGraph && dock2->width() >= 300,
                         "e: plotting a graph did not auto-expand inspector (bottomVisible="
                                 << bottomVisibleOnGraph << " width=" << dock2->width() << ")");
                CHECK221(ml2->geometry().left() >= tbl->geometry().right() - 2,
                         "e: first plot overlapped Table (ml.left=" << ml2->geometry().left()
                                                                    << " tbl.right="
                                                                    << tbl->geometry().right()
                                                                    << ")");
                if (QWidget *ph2 = ml2->findChild<QWidget *>(QStringLiteral("MultiLayerPageHost"))) {
                    CHECK221(ph2->width() <= ml2->width(),
                             "e: side-by-side plot page host clipped horizontally (pageHost="
                                     << ph2->width() << " > ml=" << ml2->width() << ")");
                }

                // Side-by-side toolbar button & action.
                auto *tileBtn = w2->findChild<QToolButton *>(
                        QStringLiteral("OriginTbStd_TileSideBySideBtn"));
                auto *tileAct = w2->findChild<QAction *>(QStringLiteral("ActionTileSideBySide"));
                CHECK221(tileBtn != nullptr && tileAct != nullptr,
                         "e: OriginTbStd_TileSideBySideBtn or ActionTileSideBySide missing");
                if (tileBtn) {
                    ml2->move(tbl->geometry().topLeft() + QPoint(24, 24));
                    pump221(25);
                    tileBtn->click();
                    pump221(60);
                    CHECK221(ml2->geometry().left() >= tbl->geometry().right() - 2,
                             "e: clicking OriginTbStd_TileSideBySideBtn did not tile side-by-side "
                             "(ml.left="
                                     << ml2->geometry().left()
                                     << " tbl.right=" << tbl->geometry().right() << ")");
                }

                // Narrow 520px MultiLayer wrap across all 4 targets.
                Graph *g2 = ml2->activeGraph();
                GraphMiniToolbar *bar = GraphMiniToolbar::instance();
                if (g2 && g2->plotWidget() && bar) {
                    g2->setXAxisTitle(QStringLiteral("Time (s)"));
                    g2->replot();
                    qApp->setProperty("torigraph_noninteractive", QVariant());
                    GraphMiniToolbar::setMiniToolbarEnabled(true);
                    ml2->resize(520, 480);
                    pump221(35);
                    const int limit = std::max(ml2->width() - 12, 360);
                    const QPoint anchor = g2->plotWidget()->canvas()->mapToGlobal(QPoint(60, 60));

                    bar->popupForAxis(g2, QwtPlot::xBottom, anchor, false);
                    CHECK221(showBar221(bar) && bar->width() <= limit + 4,
                             "e: narrow TargetAxis wrapped width " << bar->width() << " > "
                                                                   << (limit + 4));
                    if (bar->width() > limit + 4)
                        dumpWideBarChildren221(bar, "e_axis");
                    bar->cancelScheduledAndHide();

                    bar->popupForAxisTitle(g2, QwtPlot::xBottom, anchor);
                    CHECK221(showBar221(bar) && bar->width() <= limit + 4,
                             "e: narrow TargetAxisTitle wrapped width " << bar->width() << " > "
                                                                        << (limit + 4));
                    if (bar->width() > limit + 4)
                        dumpWideBarChildren221(bar, "e_axistitle");
                    bar->cancelScheduledAndHide();

                    if (g2->legend()) {
                        bar->popupForLegend(g2, g2->legend(), anchor, 0);
                        CHECK221(showBar221(bar) && bar->width() <= limit + 4,
                                 "e: narrow TargetLegend wrapped width " << bar->width() << " > "
                                                                         << (limit + 4));
                        if (bar->width() > limit + 4)
                            dumpWideBarChildren221(bar, "e_legend");
                        bar->cancelScheduledAndHide();
                    }

                    bar->popupForCurve(g2, 0, anchor);
                    CHECK221(showBar221(bar) && bar->width() <= limit + 4,
                             "e: narrow TargetCurve wrapped width " << bar->width() << " > "
                                                                    << (limit + 4));
                    if (bar->width() > limit + 4)
                        dumpWideBarChildren221(bar, "e_curve");
                    bar->cancelScheduledAndHide();

                    // EN <-> JA zero competitor branding check.
                    auto auditBranding = [&](const char *lang) {
                        if (tileBtn) {
                            CHECK221(!containsForbiddenOrigin221(tileBtn->text())
                                             && !containsForbiddenOrigin221(tileBtn->toolTip())
                                             && !containsForbiddenOrigin221(
                                                        tileBtn->accessibleName()),
                                     "e(" << lang << "): forbidden branding on tile button");
                        }
                        if (tileAct) {
                            CHECK221(!containsForbiddenOrigin221(tileAct->text())
                                             && !containsForbiddenOrigin221(tileAct->toolTip()),
                                     "e(" << lang << "): forbidden branding on tile action");
                            CHECK221(tileAct->icon().name() == QStringLiteral("split-view")
                                             && IconLoader::isRegisteredIconId(
                                                        tileAct->icon().name()),
                                     "e(" << lang
                                          << "): tile action must use registered 'split-view' "
                                             "duotone icon (got '"
                                          << tileAct->icon().name().toStdString() << "')");
                        }
                        bar->popupForAxis(g2, QwtPlot::xBottom, anchor, false);
                        if (showBar221(bar))
                            checkWidgetTextsNoOriginBranding221(bar, lang);
                        bar->cancelScheduledAndHide();

                        bar->popupForAxis(g2, QwtPlot::xBottom, anchor, true);
                        if (showBar221(bar))
                            checkWidgetTextsNoOriginBranding221(bar, lang);
                        bar->cancelScheduledAndHide();

                        bar->popupForAxisTitle(g2, QwtPlot::xBottom, anchor);
                        if (showBar221(bar))
                            checkWidgetTextsNoOriginBranding221(bar, lang);
                        bar->cancelScheduledAndHide();

                        if (g2->legend()) {
                            bar->popupForLegend(g2, g2->legend(), anchor, 0);
                            if (showBar221(bar))
                                checkWidgetTextsNoOriginBranding221(bar, lang);
                            bar->cancelScheduledAndHide();
                        }
                    };

                    w2->switchToEnglish();
                    pump221(35);
                    auditBranding("EN");

                    w2->switchToJapanese();
                    pump221(35);
                    auditBranding("JA");
                    if (auto *lockJa = dock2->findChild<QCheckBox *>(
                                QStringLiteral("InspectorLockAllAxesFont"))) {
                        bar->popupForAxis(g2, QwtPlot::xBottom, anchor, true);
                        if (showBar221(bar)) {
                            auto *bJa = visibleChild221<QToolButton>(
                                    bar, QStringLiteral("MiniAxisTickBoldBtn"));
                            CHECK221(bJa && !lockJa->text().isEmpty()
                                             && bJa->toolTip().contains(lockJa->text()),
                                     "e(JA): MiniAxisTickBoldBtn tooltip does not match Inspector "
                                     "checkbox text (cb='" << lockJa->text().toStdString()
                                     << "' tip='" << (bJa ? bJa->toolTip().toStdString() : "")
                                     << "')");
                        }
                        bar->cancelScheduledAndHide();
                    }

                    const QStringList unresolved = IconLoader::unresolvedIconNames();
                    CHECK221(unresolved.isEmpty(),
                             "e: unresolved icon names: "
                                     << unresolved.join(QStringLiteral(", ")).toStdString());
                }
            }
        }
    }
    QFile::remove(iniE);

    // 221e synchronous check: newTable + multilayerPlot with NO intervening activateSubWindow/pump.
    const QString iniSync = QDir::tempPath()
            + QStringLiteral("/torigraph_suite221esync_%1.ini")
                      .arg(QCoreApplication::applicationPid());
    QFile::remove(iniSync);
    {
        EnvGuard221 iniGuard("TORIGRAPH_SETTINGS_INI", iniSync);
        AppOwner221 app(new ApplicationWindow(), 1280, 860);
        ApplicationWindow *ws = app.win;
        ws->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        ws->switchToEnglish();
        Table *st = createTwoCurveTable221(ws, QStringLiteral("TblSync221e"));
        MultiLayer *sml = st ? ws->multilayerPlot(st,
                                                  QStringList() << QStringLiteral("Alpha")
                                                                << QStringLiteral("Beta"),
                                                  Graph::LineSymbols)
                             : nullptr;
        pump221(80);
        CHECK221(st != nullptr && sml != nullptr,
                 "e-sync: synchronous table + plot creation failed");
        if (st && sml) {
            CHECK221(sml->geometry().left() >= st->geometry().right() - 2,
                     "e-sync: synchronous newTable + multilayerPlot overlapped (ml.left="
                             << sml->geometry().left() << " tbl.right="
                             << st->geometry().right() << ")");
            // Narrow viewport (960x720) with expanded Object Manager dock: stacks cleanly without overlap.
            ws->resize(960, 720);
            pump221(40);
            ws->tileWindowsSideBySide();
            pump221(40);
            CHECK221(!st->geometry().intersects(sml->geometry()),
                     "e-sync(960x720): Table and Graph overlapped (tbl="
                             << st->geometry().x() << "," << st->geometry().y() << " "
                             << st->geometry().width() << "x" << st->geometry().height()
                             << " ml=" << sml->geometry().x() << "," << sml->geometry().y()
                             << " " << sml->geometry().width() << "x" << sml->geometry().height()
                             << ")");
            // Two stacked Tables + 1 Graph at 1280x860: all three must stay pairwise disjoint.
            ws->resize(1280, 860);
            pump221(40);
            Table *st2 = createTwoCurveTable221(ws, QStringLiteral("TblSync221e2"));
            ws->tileWindowsSideBySide();
            pump221(40);
            CHECK221(st2 && !st->geometry().intersects(st2->geometry())
                             && !st->geometry().intersects(sml->geometry())
                             && !st2->geometry().intersects(sml->geometry()),
                     "e-sync(2 tables): stacked Tables/Graph overlapped");
        }
    }
    QFile::remove(iniSync);

    if (g221Failures == 0)
        std::cout << "[PASS] Suite 221 passed.\n";
    return (g221Failures == 0) ? 0 : 1;
}
