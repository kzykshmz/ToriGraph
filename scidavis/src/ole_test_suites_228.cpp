/***************************************************************************
    File                 : ole_test_suites_228.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suites 228, 240 and 241: dialogs, ribbon, inspector and
                           translation.
                           One lettered block per fixed defect (228a, 228b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "AdvancedSignalProc.h"
#include "ApplicationWindow.h"
#include "AxesDialog.h"
#include "CurveMathTools.h"
#include "DataSetDialog.h"
#include "ErrDialog.h"
#include "ExpDecayDialog.h"
#include "LineDialog.h"
#include "ArrowMarker.h"
#include "RenameWindowDialog.h"
#include "AssociationsDialog.h"
#include "CanvasInlineTextEditor.h"
#include "ExportDialog.h"
#include "ExtraPlotTypes.h"
#include "FFTDialog.h"
#include "FFTFilter.h"
#include "FilterDialog.h"
#include "FirstRunGuide.h"
#include "FunctionDialog.h"
#include "GraphDigitizer.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "GraphStatsAndSurfaceFit.h"
#include "I18nJapanese.h"
#include "ImportASCIIDialog.h"
#include "IntDialog.h"
#include "InterpolationDialog.h"
#include "LayerDialog.h"
#include "Folder.h"
#include "Legend.h"
#include "Matrix.h"
#include "Note.h"
#include "ModernRibbonAndHud.h"
#include "ModernUiTheme.h"
#include "MultiPeakFit.h"
#include "NonLinearFit.h"
#include "OriginGadgets.h"
#include "OriginStyleUiManager.h"
#include "Plot3DDialog.h"
#include "Graph3D.h"
#include "PptxExport.h"
#include "PlotDialog.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "SafeModalDialog.h"
#include "SmoothCurveDialog.h"
#include "SurfaceDialog.h"
#include "UsageLog.h"

#include <QColorDialog>
#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QJsonObject>
#include <QMdiArea>
#include <QMenu>
#include <QMimeData>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QStackedWidget>
#include <QTableWidget>
#include <QUndoStack>
#include <QStyleOptionButton>
#include <QTemporaryDir>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <QtEndian>

#include <functional>

namespace {
int g228Failures = 0;
int g228Suite = 228;

void check228(bool ok, const char *what)
{
    if (ok)
        return;
    ++g228Failures;
    std::cerr << "Suite " << g228Suite << " FAIL: " << what << std::endl;
}

void pump228(int ms = 60)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

ApplicationWindow *window228(const QString &lang)
{
    auto *w = new ApplicationWindow();
    w->applyUserSettings();
    w->switchToLanguage(lang);
    w->confirmCloseTable = false;
    w->confirmClosePlot2D = false;
    w->confirmCloseFolder = false;
    w->resize(1280, 900);
    w->show();
    w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
    pump228();
    return w;
}

void close228(ApplicationWindow *w)
{
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

QString joined228(const QStringList &l)
{
    return l.join(QStringLiteral("; "));
}

// 228a: the entries of the Data menu work on the selected curve, not on the curve of the last
// right click (or on none at all).
void dataMenu228(ApplicationWindow *w)
{
    Table *t = w->newTable(QStringLiteral("Data228"), 6, 4);
    for (int r = 0; r < 6; ++r)
        for (int c = 0; c < 4; ++c)
            t->setCell(r, c, r * (c + 1));
    MultiLayer *ml = w->multilayerPlot(
            t, { t->colName(1), t->colName(2), t->colName(3) }, Graph::LineSymbols);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    QMenu *data = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Data"));
    auto *hide = w->findChild<QAction *>(QStringLiteral("actionHideCurve"));
    auto *hideOthers = w->findChild<QAction *>(QStringLiteral("actionHideOtherCurves"));
    auto *fullRange = w->findChild<QAction *>(QStringLiteral("actionCurveFullRange"));
    auto *editRange = w->findChild<QAction *>(QStringLiteral("actionEditCurveRange"));
    const bool ready = g && g->curves() == 3 && data && hide && hideOthers && fullRange && editRange;
    check228(ready, "228a: setup");
    if (!ready)
        return;
    w->activateSubWindow(ml);
    pump228();
    auto visible = [g]() {
        QString s;
        for (int i = 0; i < g->curves(); ++i)
            s += g->curve(i)->isVisible() ? QLatin1Char('1') : QLatin1Char('0');
        return s;
    };
    // As from the menu bar: a disabled entry does nothing, and the menu hides before it triggers.
    auto choose = [data](QAction *a) {
        emit data->aboutToShow();
        const bool enabled = a->isEnabled() && data->actions().contains(a);
        emit data->aboutToHide();
        if (enabled)
            a->trigger();
        pump228(20);
        return enabled;
    };
    auto select = [g](int i) { g->setCurrentSelection({ Graph::GraphSelection::Curve, i, -1 }); };
    QUndoStack *undo = ml->undoStack();

    // No selection: nothing changes and no Undo step appears.
    g->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
    const int undo0 = undo->count();
    for (QAction *a : { hideOthers, hide, fullRange, editRange }) {
        check228(!choose(a), "228a: a curve entry is enabled without a selected curve");
        a->trigger(); // command palette
    }
    check228(visible() == QLatin1String("111"), "228a: curves hidden without a selection");
    check228(undo->count() == undo0, "228a: Undo step without a change");

    // A right click on curve 0 must not decide what the Data menu works on afterwards.
    delete w->showCurveContextMenuImpl(g->curveKey(0));
    select(1);
    check228(choose(hide) && visible() == QLatin1String("101"),
             "228a: Hide must hide the selected curve");
    w->showAllCurves();
    select(2);
    check228(choose(hideOthers) && visible() == QLatin1String("001"),
             "228a: Hide Other Curves must keep the selected curve");
    w->showAllCurves();

    auto *dc = dynamic_cast<DataCurve *>(g->curve(1));
    select(1);
    dc->setRowRange(1, 3);
    check228(choose(fullRange) && dc->isFullRange(),
             "228a: Reset to Full Range must reset the selected curve");
    select(1);
    check228(!choose(fullRange), "228a: the curve already has its full range");

    const QVariant nonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    dc->setRowRange(1, 3);
    select(1);
    choose(editRange);
    auto *crd = w->findChild<CurveRangeDialog *>();
    check228(crd != nullptr, "228a: Edit Range opened no dialog");
    if (crd) {
        QStringList texts;
        for (QLabel *l : crd->findChildren<QLabel *>())
            texts << l->text();
        check228(texts.contains(dc->title().text()), "228a: Edit Range shows another data set");
        crd->reject();
    }
    qApp->setProperty("torigraph_noninteractive", nonInteractive);

    // The context menu itself still works on the curve it was opened on.
    select(1);
    if (QMenu *menu = w->showCurveContextMenuImpl(g->curveKey(0))) {
        check228(hide->isEnabled(), "228a: Hide disabled in the context menu");
        hide->trigger();
        delete menu;
    }
    check228(visible() == QLatin1String("011"), "228a: the context menu hid another curve");
    ml->askOnCloseEvent(false);
    w->showAllCurves();
}

// 228b: within a toolbar two buttons never show the same picture, whatever the language.
void toolbarIcons228(ApplicationWindow *w, const QString &lang)
{
    OriginStyleUiManager *om = w->originStyleUiManager();
    check228(om != nullptr, "228b: no Origin UI");
    if (!om)
        return;
    ModernUiTheme::upgradeAllWindowIcons(w); // runs once the main window is up
    QStringList same;
    for (QToolBar *tb : om->originToolBars()) {
        if (!tb)
            continue;
        QMap<QByteArray, QString> seen;
        for (QToolButton *b : tb->findChildren<QToolButton *>()) {
            if (b->objectName().startsWith(QLatin1String("qt_")) || b->icon().isNull())
                continue;
            // The format painter is given the "copy format" icon on purpose.
            if (b->objectName() == QLatin1String("OriginTbFmt_FormatPainterBtn"))
                continue;
            const QImage img = b->icon().pixmap(QSize(20, 20)).toImage().convertToFormat(
                    QImage::Format_ARGB32);
            const QByteArray key(reinterpret_cast<const char *>(img.constBits()),
                                 int(img.sizeInBytes()));
            if (seen.contains(key))
                same << seen.value(key) + QStringLiteral(" = ") + b->objectName();
            else
                seen.insert(key, b->objectName());
        }
    }
    check228(same.isEmpty(),
             qPrintable(QStringLiteral("228b (%1): same icon: ").arg(lang) + joined228(same)));
}

// 228c: the colour dialogs open with the opacity of the current colour and return it.
void colorAlpha228(ApplicationWindow *w)
{
    const QColor half(255, 0, 0, 128);
    auto acceptDialog = []() {
        QTimer::singleShot(150, qApp, []() {
            if (auto *d = qobject_cast<QColorDialog *>(QApplication::activeModalWidget()))
                d->accept();
        });
    };
    acceptDialog();
    const QColor c = SafeModal::getColor(
            half, nullptr, QString(),
            QColorDialog::DontUseNativeDialog | QColorDialog::ShowAlphaChannel);
    check228(c == half, "228c: SafeModal::getColor lost the opacity");
    acceptDialog();
    check228(SafeModal::getColor(QColor(1, 2, 3)) == QColor(1, 2, 3),
             "228c: SafeModal::getColor changed an opaque colour");

    // The inspector: open the symbol fill colour, press "Custom Color..." and accept the dialog.
    Table *t = w->newTable(QStringLiteral("Alpha228"), 4, 2);
    for (int r = 0; r < 4; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r);
    }
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::LineSymbols);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    GraphInspectorDock *dock = w->graphInspectorDock();
    check228(g && g->curves() == 1 && dock, "228c: setup");
    if (!g || g->curves() != 1 || !dock)
        return;
    g->curve(0)->setSymbol(QwtSymbol(QwtSymbol::Ellipse, QBrush(half), QPen(half, 1), QSize(9, 9)));
    dock->show();
    dock->setCollapsedRail(false);
    dock->setTargetMultiLayer(ml, true);
    g->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
    dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
    pump228();
    QPushButton *swatch = nullptr;
    for (QPushButton *b : dock->findChildren<QPushButton *>())
        if (b->property("tgInspectorRole").toString() == QLatin1String("SymbolFillColor"))
            swatch = b;
    check228(swatch != nullptr, "228c: no symbol fill colour button");
    if (!swatch)
        return;
    int ticks = 0;
    bool clicked = false, accepted = false;
    QTimer timer;
    timer.setInterval(20);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        ++ticks;
        if (auto *d = qobject_cast<QColorDialog *>(QApplication::activeModalWidget())) {
            // Another hue at the same opacity, as a user would pick it.
            QColor c = d->currentColor();
            c.setRgb(0, 0, 255, c.alpha());
            d->setCurrentColor(c);
            accepted = true;
            timer.stop();
            d->accept();
        } else if (auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
            const QList<QPushButton *> buttons = popup->findChildren<QPushButton *>();
            if (!clicked && !buttons.isEmpty()) {
                clicked = true;
                buttons.first()->click();
            } else if (ticks > 150) {
                timer.stop();
                popup->close();
            }
        }
    });
    const QVariant nonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    timer.start();
    swatch->click();
    timer.stop();
    qApp->setProperty("torigraph_noninteractive", nonInteractive);
    check228(accepted, "228c: the Custom Color dialog did not open");
    check228(g->curve(0)->symbol().brush().color() == QColor(0, 0, 255, 128),
             "228c: the inspector's Custom Color dialog made the symbol fill opaque");
}

// 228d: no text of the digitizer window is cut off at its default size.
void digitizer228(ApplicationWindow *w, const QString &lang)
{
    QStringList cut;
    bool seen = false;
    QTimer::singleShot(400, w, [&]() {
        auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg)
            return;
        seen = true;
        for (QLabel *l : dlg->findChildren<QLabel *>()) {
            if (!l->isVisible() || l->text().isEmpty())
                continue;
            const bool ok = l->wordWrap() ? l->height() >= l->heightForWidth(l->width())
                                          : l->width() >= l->sizeHint().width();
            if (!ok)
                cut << l->text();
        }
        for (QAbstractButton *b : dlg->findChildren<QAbstractButton *>())
            if (b->isVisible() && !b->text().isEmpty() && b->width() < b->minimumSizeHint().width())
                cut << b->text();
        dlg->reject();
    });
    GraphDigitizer::showDigitizerDialog(w);
    check228(seen, "228d: digitizer did not open");
    check228(cut.isEmpty(),
             qPrintable(QStringLiteral("228d (%1): cut off: ").arg(lang) + joined228(cut)));
}

// 228e: the check box of the first-run guide shows its frame while unchecked.
void guideCheckBox228(ApplicationWindow *w)
{
    MultiLayer *ml = w->newGraph(QStringLiteral("Guide228"));
    auto *card = qobject_cast<FirstRunGuideCard *>(ToriFirstRunGuide::showOn(ml));
    check228(card && card->dontShowAgainBox(), "228e: no guide card");
    if (!card || !card->dontShowAgainBox())
        return;
    pump228();
    QCheckBox *box = card->dontShowAgainBox();
    QStyleOptionButton opt;
    opt.initFrom(box);
    const QRect r = box->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &opt, box);
    const QImage img = card->grab(QRect(box->mapTo(card, r.topLeft()), r.size())).toImage();
    int lo = 255, hi = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const int g = qGray(img.pixel(x, y));
            lo = qMin(lo, g);
            hi = qMax(hi, g);
        }
    }
    check228(!box->isChecked() && hi - lo >= 40,
             qPrintable(QStringLiteral("228e: the unchecked box has no visible frame (contrast %1)")
                                .arg(hi - lo)));
    card->closeCard();
}

QStringList labels228(QWidget *w)
{
    QStringList out;
    for (QLabel *l : w->findChildren<QLabel *>())
        out << l->text();
    return out;
}

// 228f: dialog texts (Japanese).
void japaneseTexts228(ApplicationWindow *w)
{
    // The separators must be translated in the first Export dialog of the session.
    {
        ExportDialog d(w);
        QStringList items;
        for (QComboBox *c : d.findChildren<QComboBox *>())
            for (int i = 0; i < c->count(); ++i)
                items << c->itemText(i);
        check228(items.contains(QString::fromUtf8("タブ (TAB) — TSV"))
                         && !items.contains(QStringLiteral("Tab (TAB) - TSV")),
                 "228f: Export ASCII separators not translated the first time");
    }
    {
        InterpolationDialog d(w);
        check228(labels228(&d).contains(QString::fromUtf8("手法"))
                         && !labels228(&d).contains(QString::fromUtf8("平滑化手法")),
                 "228f: Interpolation 'Method' reads as a smoothing method");
        SmoothCurveDialog s(1, w);
        check228(labels228(&s).contains(QString::fromUtf8("平滑化手法")),
                 "228f: Smoothing 'Method' label changed");
    }
    {
        // Opening the Axes dialog must not rename the buttons that only clear check marks.
        const QString before = ApplicationWindow::tr("Clear All");
        check228(before == QString::fromUtf8("選択解除"), "228f: Clear All before the Axes dialog");
        AxesDialog d;
        check228(ApplicationWindow::tr("Clear All") == before,
                 "228f: the Axes dialog renamed 'Clear All' of other dialogs");
        auto *clear = d.findChild<QPushButton *>(QStringLiteral("AxesDialogClearSpecialTicksBtn"));
        check228(clear && clear->text() == QString::fromUtf8("すべて削除"),
                 "228f: 'Clear All' of the special ticks changed");
    }
    {
        FilterDialog d(FFTFilter::BandBlock, w);
        check228(labels228(&d).contains(QString::fromUtf8("DC オフセットを除去")),
                 "228f: DC offset label not translated");
    }
}

// 228af: short words with more than one meaning are translated as they are used.
void wordSenses228()
{
    struct Case
    {
        const char *what;
        QString shown;
        const char *expected;
    };
    const QVector<Case> cases = {
        { "3D dialog: tab with style and size of the points", Plot3DDialog::tr("Points"), "点" },
        { "ribbon: menu of the peak tools", ModernRibbonBar::tr("Peaks"), "ピーク" },
        { "ribbon: menu of the filters", ModernRibbonBar::tr("Filter"), "フィルタ" },
        { "recovery question", ApplicationWindow::tr("Restore"), "復元する" },
        { "properties: number of windows", ApplicationWindow::tr("Contents"), "内容" },
        { "text editor: insert a unit", CanvasInlineTextEditor::tr("Unit"), "単位" },
        { "symbol shape", OriginStyleUiManager::tr("Cross"), "バツ" },
        { "symbol shape", GraphMiniToolbar::tr("Cross"), "バツ (×)" },
        { "line style", OriginStyleUiManager::tr("Dot"), "点線" },
        { "line style", Graph::tr("Dot"), "点線" },
        { "line style", GraphMiniToolbar::tr("Dot"), "点線" },
        { "name of a fit curve", MultiPeakFit::tr("Fit"), "フィット" },
        { "name of a fit curve", Fit::tr("Fit"), "フィット" },
        { "model in the log", NonLinearFit::tr("Fit"), "フィット" },
        { "worksheet of residuals", Fit::tr("Residuals"), "残差" },
        { "tab with the pen of a curve", PlotDialog::tr("Line"), "線" },
        { "axis of the color bar", PlotDialog::tr("Axis"), "軸" },
        { "axis list", AxesDialog::tr("Axis"), "軸" },
    };
    for (const Case &c : cases)
        check228(c.shown == QString::fromUtf8(c.expected),
                 qPrintable(QStringLiteral("228af: %1 reads '%2'").arg(QLatin1String(c.what), c.shown)));
}

MultiLayer *samplePlot228(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 11, 2);
    for (int r = 0; r < 11; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, 3.0 * r + 5.0);
    }
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::LineSymbols);
    w->activateSubWindow(ml);
    pump228();
    return ml;
}

// 228g: a dialog taller than the screen opens in a scroll area. The fit used to replace the
// dialog's layout while Qt was activating it, which crashed the application.
void tallDialogs228(ApplicationWindow *w)
{
    auto check = [](QDialog *dlg, QDialogButtonBox *box, const char *how) {
        const QRect screen = dlg->screen()->availableGeometry();
        auto *scroll = dlg->findChild<QScrollArea *>(QStringLiteral("ToriScreenFitScrollArea"));
        const bool ok = scroll && scroll->isVisible() && scroll->widget()->isVisible()
                && dlg->height() <= screen.height() && box->isVisible()
                && !scroll->isAncestorOf(box)
                && dlg->rect().contains(QRect(box->mapTo(dlg, QPoint(0, 0)), box->size()));
        check228(ok, qPrintable(QStringLiteral("228g: tall dialog, %1").arg(QLatin1String(how))));
    };
    for (bool grid : { false, true }) {
        for (bool modal : { true, false }) {
            QDialog dlg(w);
            auto *content = new QWidget(&dlg);
            auto *contentLayout = new QVBoxLayout(content);
            for (int i = 0; i < 120; ++i)
                contentLayout->addWidget(new QLabel(QString::number(i)));
            auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
            if (grid) {
                auto *l = new QGridLayout(&dlg);
                l->addWidget(content, 0, 0, 1, 2);
                l->addWidget(box, 1, 0, 1, 2);
            } else {
                auto *l = new QVBoxLayout(&dlg);
                l->addWidget(content);
                l->addWidget(box);
            }
            if (modal) {
                QTimer::singleShot(150, &dlg, [&]() {
                    check(&dlg, box, "exec");
                    dlg.reject();
                });
                dlg.exec();
            } else {
                dlg.show();
                pump228(120);
                check(&dlg, box, "show");
            }
        }
    }
}

// 228h: Page Setup, the Plot Details page tab and the inspector show the page as it is; OK without
// a change leaves it alone, and a px size that the window does not allow is shown as achieved.
void pageSize228(ApplicationWindow *w)
{
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Page228"));
    QWidget *canvas = ml->canvasWidget();
    const QSize before = canvas->size();
    check228(before != QSize(640, 640), "228h: setup (the page follows the window)");
    auto shown = [](QDialog *d) {
        const QList<QDoubleSpinBox *> s = d->findChildren<QDoubleSpinBox *>();
        return QSizeF(s.value(0)->value(), s.value(1)->value());
    };
    auto button = [](QDialog *d, const QString &text) {
        for (QPushButton *b : d->findChildren<QPushButton *>())
            if (b->text() == text)
                return b;
        return static_cast<QPushButton *>(nullptr);
    };
    QSizeF first, typed;
    QTimer::singleShot(150, w, [&]() {
        auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d)
            return;
        first = shown(d);
        if (QPushButton *ok = button(d, MultiLayer::tr("&OK")))
            ok->click();
        else
            d->reject();
    });
    ml->showPageSetupDialog();
    pump228();
    check228(first == QSizeF(before), "228h: Page Setup does not show the real page size");
    check228(canvas->size() == before, "228h: OK without a change resized the page");

    PythonAutomationServer srv(w);
    const QJsonObject page =
            srv.handleRpcRequest(
                       QJsonObject{ { "jsonrpc", "2.0" },
                                    { "id", 1 },
                                    { "method", "graph.get_info" },
                                    { "params", QJsonObject{ { "graph", ml->name() } } } })
                    .value(QStringLiteral("result"))
                    .toObject();
    check228(page.value(QStringLiteral("page_width")).toDouble() == before.width()
                     && page.value(QStringLiteral("page_height")).toDouble() == before.height(),
             "228h: graph.get_info does not report the real page size");

    GraphInspectorDock *dock = w->graphInspectorDock();
    auto *pw = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorPageWidth"));
    auto *ph = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorPageHeight"));
    dock->setTargetMultiLayer(ml, true);
    pump228();
    check228(pw && ph && pw->value() == before.width() && ph->value() == before.height(),
             "228h: the inspector does not show the real page size");

    QTimer::singleShot(150, w, [&]() {
        auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d)
            return;
        const QList<QDoubleSpinBox *> s = d->findChildren<QDoubleSpinBox *>();
        s.at(0)->setValue(5000.0);
        s.at(1)->setValue(400.0);
        if (QPushButton *apply = button(d, MultiLayer::tr("&Apply")))
            apply->click();
        typed = shown(d);
        d->reject();
    });
    ml->showPageSetupDialog();
    pump228();
    check228(typed.width() < 5000.0 && typed == QSizeF(canvas->size()),
             "228h: a size the window limited stays in Page Setup as typed");

    // Page view fixes the page at the size it has.
    const QSize now = canvas->size();
    ml->setPageViewMode(true);
    check228(ml->pageWidthPhysical() == now.width() && ml->pageHeightPhysical() == now.height(),
             "228h: Page View Mode took another page size");
    ml->askOnCloseEvent(false);
}

// 228i: once an inspector field has applied its text, Undo reverts the graph, not the text only.
void inspectorUndo228(ApplicationWindow *w)
{
    const QVariant nonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Undo228"));
    // Undo rebuilds the layers, so the graph is looked up each time.
    auto graph = [ml]() { return ml->activeGraph(); };
    GraphInspectorDock *dock = w->graphInspectorDock();
    dock->show();
    dock->setCollapsedRail(false);
    dock->setTargetMultiLayer(ml, true);
    dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
    pump228();
    auto axisMax = [graph]() { return graph()->plotWidget()->axisScaleDiv(QwtPlot::xBottom)->upperBound(); };
    const double max0 = axisMax();
    const QString text0 = QString::number(max0);
    QLineEdit *field = nullptr;
    for (QLineEdit *e : dock->findChildren<QLineEdit *>())
        if (e->isVisible() && e->text() == text0)
            field = e;
    check228(field != nullptr, "228i: no field with the axis maximum");
    if (field) {
        QApplication::setActiveWindow(w);
        field->setFocus();
        auto key = [&](int k, Qt::KeyboardModifiers m, const QString &text) {
            QKeyEvent press(QEvent::KeyPress, k, m, text);
            QApplication::sendEvent(QApplication::focusWidget(), &press);
            pump228(30);
        };
        // As Qt does it: a key that the focused widget does not claim goes to the menu shortcut.
        auto shortcut = [&](int k, QAction *action) {
            QKeyEvent over(QEvent::ShortcutOverride, k, Qt::ControlModifier);
            over.ignore();
            QApplication::sendEvent(QApplication::focusWidget(), &over);
            if (over.isAccepted())
                key(k, Qt::ControlModifier, QString());
            else
                action->trigger();
            pump228();
        };
        check228(QApplication::focusWidget() == field, "228i: setup (focus)");
        auto *undo = w->findChild<QAction *>(QStringLiteral("actionUndo"));
        auto *redo = w->findChild<QAction *>(QStringLiteral("actionRedo"));
        auto type15 = [&]() {
            field->setFocus();
            field->selectAll();
            key(Qt::Key_1, Qt::NoModifier, QStringLiteral("1"));
            key(Qt::Key_5, Qt::NoModifier, QStringLiteral("5"));
        };
        // Text that was not applied yet is undone in the field.
        type15();
        shortcut(Qt::Key_Z, undo);
        check228(axisMax() == max0 && field->text() != QLatin1String("15"),
                 "228i: Ctrl+Z while typing must undo the typing");
        dock->setTargetMultiLayer(ml, true);
        for (int viaToolbar = 0; viaToolbar < 2; ++viaToolbar) {
            type15();
            key(Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
            check228(axisMax() == 15.0, "228i: setup (typed maximum)");
            if (viaToolbar) {
                undo->trigger();
                pump228();
            } else {
                shortcut(Qt::Key_Z, undo);
            }
            check228(axisMax() == max0 && field->text() == text0,
                     viaToolbar ? "228i: the first toolbar Undo did not revert the graph"
                                : "228i: the first Ctrl+Z did not revert the graph");
            shortcut(Qt::Key_Y, redo);
            check228(axisMax() == 15.0, "228i: Ctrl+Y did not redo the graph change");
            shortcut(Qt::Key_Z, undo);
        }
        // A spin box has no text to undo after a step: the key goes to the graph.
        auto *size = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorAxisTitleSize"));
        check228(size != nullptr, "228i: no axis title size box");
        if (size) {
            const double pt0 = graph()->axisTitleFont(QwtPlot::xBottom).pointSizeF();
            size->setFocus();
            size->stepUp();
            pump228();
            check228(graph()->axisTitleFont(QwtPlot::xBottom).pointSizeF() != pt0, "228i: setup (step)");
            shortcut(Qt::Key_Z, undo);
            check228(graph()->axisTitleFont(QwtPlot::xBottom).pointSizeF() == pt0,
                     "228i: Ctrl+Z in a spin box did not revert the graph");
        }
    }
    ml->askOnCloseEvent(false);
    qApp->setProperty("torigraph_noninteractive", nonInteractive);
}

// 228j: undoing a preset also takes back the view zoom the preset chose; a zoom the user chose
// stays.
void presetUndoZoom228(ApplicationWindow *w)
{
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Zoom228"));
    for (const char *id : { "isij_85mm", "slide_28pt" }) {
        const double z0 = ml->pageZoom();
        const QSize page0 = ml->canvasWidget()->size();
        check228(ml->applyStylePresetById(QLatin1String(id)), "228j: preset");
        pump228();
        const double z1 = ml->pageZoom();
        check228(qAbs(z1 - z0) > 0.05, "228j: setup (the preset zooms)");
        ml->undoStack()->undo();
        pump228();
        check228(qAbs(ml->pageZoom() - z0) < 1e-6 && ml->canvasWidget()->size() == page0,
                 qPrintable(QStringLiteral("228j: Undo of %1 left the zoom at %2")
                                    .arg(QLatin1String(id))
                                    .arg(ml->pageZoom())));
        ml->undoStack()->redo();
        pump228();
        check228(qAbs(ml->pageZoom() - z1) < 1e-6, "228j: Redo lost the preset's zoom");
        ml->undoStack()->undo();
        pump228();
    }
    ml->applyStylePresetById(QStringLiteral("isij_85mm"));
    ml->setPageZoom(1.2); // by the user
    ml->undoStack()->undo();
    pump228();
    check228(qAbs(ml->pageZoom() - 1.2) < 1e-6, "228j: Undo changed the zoom the user chose");
    ml->askOnCloseEvent(false);
}

// 228k: the recalculation badge keeps off the notes of the graph and is translated.
void recalcBadge228(ApplicationWindow *w, const QString &lang)
{
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Badge228"));
    Graph *g = ml->activeGraph();
    Table *t = w->table(QStringLiteral("Badge228"));
    RecalcManager *mgr = RecalcManager::instance(w);
    mgr->registerLink(w, g, t, g->analysableCurvesList().value(0), QStringLiteral("BadgeFit228"),
                      RecalcManager::OpLinearFit);
    pump228();
    QWidget *canvas = g->plotWidget()->canvas();
    auto *badge = canvas->findChild<QPushButton *>(QStringLiteral("ToriGraphRecalcLockBadge"));
    check228(badge && badge->isVisible(), "228k: no badge");
    if (!badge)
        return;
    const QString want = lang == QLatin1String("ja") ? QString::fromUtf8("[自動 ✓]")
                                                     : QString::fromUtf8("[Auto ✓]");
    check228(badge->text() == want,
             qPrintable(QStringLiteral("228k (%1): badge text %2").arg(lang, badge->text())));
    Legend *note = g->newLegend(QStringLiteral("Gauss (Condition A)\nR = 0.99"));
    auto covered = [&]() {
        for (int id : g->textMarkerKeys())
            if (Legend *l = g->textMarker(id))
                if (l->isVisible() && l->rect().intersects(badge->geometry()))
                    return true;
        return false;
    };
    for (const QPoint &p : { QPoint(10, 10), QPoint(canvas->width() - 150, 10), QPoint(10, 10) }) {
        note->setOrigin(p);
        g->replot();
        canvas->grab(); // the test desktop is hidden: nothing is painted by itself there
        pump228();
        check228(!covered() && canvas->rect().contains(badge->geometry()),
                 "228k: the badge covers a note");
    }
    mgr->setGraphRecalcMode(g, RecalcManager::Disabled);
    check228(badge->text() == (lang == QLatin1String("ja") ? QString::fromUtf8("[再計算オフ]")
                                                           : QStringLiteral("[Recalc Off]")),
             "228k: text of the switched-off badge");
    ml->askOnCloseEvent(false);
}

// 228o: the parameter sheet of an analysis started from a graph stays behind the graph (outside a
// workbook too), so that the next Undo or edit goes to the graph.
void resultSheetBehind228(ApplicationWindow *w)
{
    MultiLayer *book = samplePlot228(w, QStringLiteral("Book228"));
    Table *hiddenSheet = RecalcManager::createWorkbookResultSheet(
            w, w->table(QStringLiteral("Book228")), QStringLiteral("FitNL"), 3, 2, QString(), false);
    pump228();
    check228(hiddenSheet && hiddenSheet->isHidden() && w->activeWindow() == book,
             "228o: setup (hidden result sheet)");
    // When the application gets the focus back (the fit dialog was closed), Qt activates the last
    // window of this list, hidden or not.
    const QList<QMdiSubWindow *> order = w->findChild<QMdiArea *>()->subWindowList(
            QMdiArea::ActivationHistoryOrder);
    check228(!order.isEmpty() && order.last() == book,
             "228o: the hidden result sheet is next to become the active window");
    book->askOnCloseEvent(false);

    w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Sheet228"));
    Table *t = w->table(QStringLiteral("Sheet228"));
    Table *kept = RecalcManager::createWorkbookResultSheet(w, t, QStringLiteral("FitNL"), 3, 2,
                                                           QString(), false);
    pump228();
    check228(kept && w->activeWindow() == ml, "228o: the result sheet took the place of the graph");
    Table *shown = RecalcManager::createWorkbookResultSheet(w, t, QStringLiteral("FitNL"), 3, 2,
                                                            QString(), true);
    pump228();
    check228(shown && w->activeWindow() == shown, "228o: the requested sheet is not active");
    ml->askOnCloseEvent(false);
}

// 228p: a peak fit is one Undo step of its graph, as the other fits are.
void peakFitUndo228(ApplicationWindow *w)
{
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Peak228"));
    Table *t = w->table(QStringLiteral("Peak228"));
    for (int r = 0; r < 11; ++r)
        t->setCell(r, 1, 2.0 + 50.0 * std::exp(-0.3 * (r - 5.0) * (r - 5.0)));
    pump228();
    const int before = ml->activeGraph()->curves();
    const int steps = ml->undoStack()->count();
    {
        MultiPeakFit fit(w, ml->activeGraph(), MultiPeakFit::Gauss, 1);
        fit.setDataFromCurve(t->colName(1));
        fit.fit();
    }
    pump228();
    check228(ml->activeGraph()->curves() == before + 1, "228p: setup (fit curve)");
    check228(ml->undoStack()->count() == steps + 1, "228p: the peak fit is not an Undo step");
    ml->undoStack()->undo();
    pump228();
    check228(ml->activeGraph()->curves() == before, "228p: Undo left the fit curve");
    ml->askOnCloseEvent(false);
}

// 228l: "text" in a tooltip does not give an entry the icon of the TeX / PDF export.
void textIsNotTex228(ApplicationWindow *w)
{
    ModernUiTheme::upgradeAllWindowIcons(w);
    auto image = [w](const char *name) {
        auto *a = w->findChild<QAction *>(QLatin1String(name));
        return a ? a->icon().pixmap(QSize(20, 20)).toImage() : QImage();
    };
    const QImage painter = image("actionFormatPainter");
    check228(!painter.isNull() && painter != image("actionExportPDF"),
             "228l: Format Painter shows the PDF export icon");
    check228(painter == image("actionCopyGraphFormat"), "228l: Format Painter icon");
}

// 228m: every tab label of the usage records is readable at the default size.
void usageTabs228(ApplicationWindow *w, const QString &lang)
{
    UsageSummaryDialog d(w);
    d.show();
    pump228();
    auto *tabs = d.findChild<QTabWidget *>();
    QTabBar *bar = tabs ? tabs->tabBar() : nullptr;
    check228(bar && bar->count() == 4, "228m: tabs");
    if (!bar)
        return;
    for (int i = 0; i < bar->count(); ++i)
        check228(bar->rect().contains(bar->tabRect(i))
                         && tabs->rect().contains(QRect(bar->mapTo(tabs, bar->tabRect(i).topLeft()),
                                                        bar->tabRect(i).size())),
                 qPrintable(QStringLiteral("228m (%1): cut off: %2").arg(lang, bar->tabText(i))));
}

// 228n: messages and labels that were English or misleading in the Japanese UI.
void japaneseMessages228(ApplicationWindow *w)
{
    check228(ErrDialog::tr("Please select an error column.")
                     == QString::fromUtf8("誤差の列を選択してください。"),
             "228n: Add Error Bars message is English");
    LayerDialog d(w);
    QStringList titles;
    for (QGroupBox *b : d.findChildren<QGroupBox *>())
        titles << b->title();
    check228(titles.contains(QString::fromUtf8("揃え"))
                     && !titles.contains(QString::fromUtf8("文字揃え")),
             qPrintable(QStringLiteral("228n: Arrange Layers groups: ") + joined228(titles)));

    // The reason why a typed limit is refused.
    const QVariant nonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    FilterDialog filter(FFTFilter::LowPass, w);
    filter.show();
    pump228();
    QString reason;
    QTimer::singleShot(150, &filter, [&]() {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            reason = box->text();
            box->reject();
        }
    });
    if (auto *start = filter.findChild<QLineEdit *>())
        start->setText(QStringLiteral("abc"));
    for (QPushButton *b : filter.findChildren<QPushButton *>())
        if (b->isDefault())
            b->click();
    check228(reason == QString::fromUtf8("不明な記述または構文エラー \"abc\" です。"),
             qPrintable(QStringLiteral("228n: message for a limit that is no number: ") + reason));
    qApp->setProperty("torigraph_noninteractive", nonInteractive);
}

// Counts the deactivations the application reports on its own.
struct DeactivationCounter228 : QObject
{
    int count = 0;
    DeactivationCounter228() { qApp->installEventFilter(this); }
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::ApplicationDeactivate || e->type() == QEvent::WindowDeactivate)
            ++count;
        return false;
    }
};

// 228q: the graph toolbar is not dismissed by what an earlier focus change left behind.
void miniToolbarStaleChecks228(ApplicationWindow *w)
{
    const QVariant nonInteractive = qApp->property("torigraph_noninteractive");
    const bool enabled = GraphMiniToolbar::isMiniToolbarEnabled();
    qApp->setProperty("torigraph_noninteractive", false);
    GraphMiniToolbar::setMiniToolbarEnabled(true);
    MultiLayer *ml = samplePlot228(w, QStringLiteral("MiniBar228"));
    GraphMiniToolbar *bar = GraphMiniToolbar::instance();
    auto show = [&]() {
        Graph *g = ml->activeGraph();
        bar->popupForAxis(g, QwtPlot::xBottom, g->mapToGlobal(QPoint(40, 40)), false);
        QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
        return bar->isVisible();
    };
    auto pumpUntil = [](const QElapsedTimer &since, int ms) {
        while (since.elapsed() < ms)
            QApplication::processEvents(QEventLoop::AllEvents, 5);
    };

    // Hiding the bar withdraws the check that a deactivation asked for (no timing involved).
    {
        const auto *check = bar->findChild<QTimer *>(QStringLiteral("MiniToolbarBackgroundTimer"));
        const bool entered = show() && bar->enterKeyboardFocus();
        QEvent deactivate(QEvent::ApplicationDeactivate);
        QApplication::sendEvent(qApp, &deactivate);
        check228(entered && check && check->isActive(), "228q: setup (check after 400 ms)");
        bar->leaveKeyboardFocus(true);
        check228(check && !check->isActive(), "228q: the check outlives the toolbar it is for");
        pump228();
    }

    // The same as the user sees it. These two parts have to act within the 400 ms; a run in which
    // the machine was too slow for that says nothing and is repeated (a sanitizer build may never
    // be fast enough).
    auto tooSlow = [](const char *what) {
        std::cout << "Suite 228 note: too slow to observe: " << what << std::endl;
    };
    // The end of the first Alt+F10 must not count for the second one.
    bool looked = false, kept = false;
    for (int attempt = 0; attempt < 20 && !looked; ++attempt) {
        QElapsedTimer first, second;
        first.start();
        const bool entered = show() && bar->enterKeyboardFocus();
        bar->leaveKeyboardFocus(true);
        pumpUntil(first, 300);
        second.start();
        const bool again = show() && bar->enterKeyboardFocus();
        pumpUntil(first, 450);
        looked = entered && again && second.elapsed() < 350;
        // What the main window does while the activation moves to the bar.
        bar->cancelScheduledAndHide();
        kept = bar->isVisible();
        bar->leaveKeyboardFocus(true);
        pump228();
    }
    if (!looked)
        tooSlow("keyboard focus twice");
    check228(kept || !looked, "228q: the first Alt+F10 ended the protection of the second one");

#ifdef Q_OS_WIN
    // A deactivation reported while the bar had the keyboard must not hide a later popup.
    looked = kept = false;
    for (int attempt = 0; attempt < 20 && !looked; ++attempt) {
        const bool entered = show() && bar->enterKeyboardFocus();
        QElapsedTimer reported;
        reported.start();
        QEvent deactivate(QEvent::ApplicationDeactivate);
        QApplication::sendEvent(qApp, &deactivate);
        bar->leaveKeyboardFocus(true);
        pumpUntil(reported, 80);
        ::SetFocus(nullptr); // no active window for a moment, as while the activation moves
        while (QGuiApplication::applicationState() == Qt::ApplicationActive
               && reported.elapsed() < 250)
            QApplication::processEvents(QEventLoop::AllEvents, 5);
        const bool shown = show() && reported.elapsed() < 390;
        DeactivationCounter228 later; // a new deactivation may hide the bar: run says nothing
        pumpUntil(reported, 480);
        looked = entered && shown && later.count == 0
                && QGuiApplication::applicationState() != Qt::ApplicationActive;
        kept = bar->isVisible();
        bar->cancelScheduledAndHide();
        QApplication::setActiveWindow(w);
        w->activateWindow();
        pump228();
    }
    if (!looked)
        tooSlow("popup without an active window");
    check228(kept || !looked, "228q: an old deactivation hid a new toolbar");
#endif
    GraphMiniToolbar::setMiniToolbarEnabled(enabled);
    qApp->setProperty("torigraph_noninteractive", nonInteractive);
    ml->askOnCloseEvent(false);
}

// 228r: a px page that follows its window is zoomed from the size it has, and neither a zoom
// there and back nor a page background changes that size.
void pageZoomFollowsWindow228(ApplicationWindow *w)
{
    auto text = [](const char *what, const QSize &got, const QSize &want) {
        return QStringLiteral("228r: %1: %2x%3 instead of %4x%5")
                .arg(QLatin1String(what)).arg(got.width()).arg(got.height())
                .arg(want.width()).arg(want.height()).toLocal8Bit();
    };
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Zoom228"));
    QWidget *canvas = ml->canvasWidget();
    ml->resize(ml->width() - 60, ml->height() - 90);
    pump228();
    const QSize page = canvas->size();
    const QRect layer = ml->activeGraph()->geometry();
    check228(page != QSize(640, 640), "228r: setup (the page follows the window)");

    ml->setPageBackgroundColor(QColor(255, 250, 230));
    check228(canvas->size() == page, text("background", canvas->size(), page).constData());
    pump228();
    check228(canvas->size() == page && ml->activeGraph()->geometry() == layer,
             text("background, later", canvas->size(), page).constData());

    const QSize half(qRound(page.width() * 0.5), qRound(page.height() * 0.5));
    ml->setPageZoom(0.5);
    pump228();
    check228(canvas->size() == half, text("zoom 50 %", canvas->size(), half).constData());
    check228(ml->currentPageSize() == QSizeF(page), "228r: the zoom changed the page size");
    for (double zoom : { 1.0, 1.25, 1.0, 0.75, 1.0 }) {
        ml->setPageZoom(zoom);
        pump228();
    }
    check228(canvas->size() == page, text("back to 100 %", canvas->size(), page).constData());

    // "Fit page" takes its factor from the same size.
    ml->fitPageZoomToViewport();
    pump228();
    const QSize fitted(qRound(page.width() * ml->pageZoom()), qRound(page.height() * ml->pageZoom()));
    check228(qAbs(ml->pageZoom() - 1.0) > 0.01 && canvas->size() == fitted,
             text("fit page", canvas->size(), fitted).constData());
    ml->askOnCloseEvent(false);
}

// 228s: texts (error bar dialog, Inspector presets, t-test and ANOVA results, Undo label, update
// error) that had no Japanese entry.
void untranslated228()
{
    const QStringList sources = {
        QStringLiteral("Unbiased Standard Deviation of entire Y column (uniform)"),
        QStringLiteral("set numeric display options"),
        QStringLiteral("Invalid executable name supplied for Windows staging updater script."),
        QStringLiteral("ISIJ 1-Col (85 mm)"),
        QStringLiteral("Large Slide (185 mm)"),
        QStringLiteral("Journal 2-Col (175 mm)"),
        QStringLiteral("t-Test"),
        QStringLiteral("One-Way ANOVA")
    };
    for (const QString &en : sources) {
        const QString ja = ToriGraphFullJapaneseTranslator::lookupJapanese(en);
        check228(!ja.isEmpty() && ja != en,
                 qPrintable(QStringLiteral("228s: no Japanese text: ") + en));
    }
}

// 228t: a fit chosen in the menu whose dialog is followed by an error message. The menu bar is
// rebuilt while the dialog is open (window activation does that); the menu that runs the
// command must stay alive until the command has returned, and must go away afterwards.
void menuOutlivesCommand228(ApplicationWindow *w)
{
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Fail228"));
    const QVariant nonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    QPointer<QMenu> running;
    int boxes = 0, deleted = 0;
    QTimer driver;
    driver.setInterval(30);
    QPointer<QWidget> seen;
    QObject::connect(&driver, &QTimer::timeout, [&]() {
        QWidget *modal = QApplication::activeModalWidget();
        const bool same = modal && modal == seen.data();
        seen = modal;
        if (auto *box = qobject_cast<QMessageBox *>(modal)) {
            if (!same)
                return;
            ++boxes;
            if (!running)
                ++deleted;
            box->button(QMessageBox::Ok)->click();
        } else if (auto *dlg = qobject_cast<QDialog *>(modal)) {
            if (!same) {
                w->customMenu(ml);
                return;
            }
            const QList<QLineEdit *> edits = dlg->findChildren<QLineEdit *>();
            if (edits.size() > 1)
                edits.at(1)->setText(QStringLiteral("  ")); // no parameters: the fit fails
            if (auto *buttons = dlg->findChild<QDialogButtonBox *>())
                buttons->button(QDialogButtonBox::Ok)->click();
        }
    });
    driver.start();
    const int rounds = 3;
    for (int i = 0; i < rounds; ++i) {
        w->activateSubWindow(ml);
        pump228();
        running = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Analysis_Fitting"));
        auto *action = w->findChild<QAction *>(QStringLiteral("actionImplicitODRFit"));
        check228(running && action && running->actions().contains(action), "228t: no menu entry");
        if (!running || !action)
            break;
        running->popup(w->geometry().center());
        running->setActiveAction(action);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(running.data(), &enter);
        pump228(300);
        check228(!running, "228t: a replaced menu was never deleted");
    }
    driver.stop();
    qApp->setProperty("torigraph_noninteractive", nonInteractive);
    check228(boxes == rounds, "228t: a failed fit showed no message");
    check228(deleted == 0, "228t: the menu was deleted while its command was running");
    ml->askOnCloseEvent(false);
}
//! Runs @p open (which may block in exec()); hands every new dialog once to @p act and closes
//! every message box. Returns the texts of the message boxes.
QStringList runDialog228(const std::function<void()> &open,
                         const std::function<void(QDialog *)> &act = {})
{
    const QVariant nonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    QStringList messages;
    QPointer<QWidget> done;
    QTimer driver;
    driver.setInterval(20);
    QObject::connect(&driver, &QTimer::timeout, [&]() {
        QWidget *modal = QApplication::activeModalWidget();
        if (!modal || modal == done.data())
            return;
        done = modal;
        if (auto *box = qobject_cast<QMessageBox *>(modal)) {
            messages << box->text();
            box->accept();
        } else if (auto *dlg = qobject_cast<QDialog *>(modal)) {
            if (dlg->property("seen228").toBool())
                return;
            dlg->setProperty("seen228", true);
            if (act)
                act(dlg);
            else
                dlg->reject();
        }
    });
    driver.start();
    open();
    driver.stop();
    qApp->setProperty("torigraph_noninteractive", nonInteractive);
    return messages;
}

Table *table228(ApplicationWindow *w, const QString &name, const QVector<QVector<double>> &cols)
{
    Table *t = w->newTable(name, cols.first().size(), cols.size());
    for (int c = 0; c < cols.size(); ++c)
        for (int r = 0; r < cols[c].size(); ++r)
            t->column(c)->setValueAt(r, cols[c][r]);
    return t;
}

Graph *plot228(ApplicationWindow *w, Table *t)
{
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::LineSymbols);
    ml->askOnCloseEvent(false);
    w->activateSubWindow(ml);
    pump228();
    return ml->activeGraph();
}

// 228u: number boxes for a value in the units of the data (1e-9, 1e9 ...) keep every digit.
void dataValueBoxes228(ApplicationWindow *w)
{
    QVector<double> x, y;
    for (int i = 0; i <= 20; ++i) {
        x << i * 1e-7;
        y << 2e-9 + 3e-3 * x.last() + (i == 10 ? 5e-9 : 0.0);
    }
    Table *t = table228(w, QStringLiteral("Tiny228"), { x, y });
    Graph *g = plot228(w, t);

    struct Case
    {
        const char *name;
        int boxes;
        std::function<void()> open;
    };
    const QVector<Case> cases = {
        { "subtract line", 4, [&]() { CurveMathTools::showSubtractLineDialog(w, g); } },
        { "normalize", 1, [&]() { CurveMathTools::showNormalizeDialog(w, g); } },
        { "X/Y lookup", 1, [&]() { CurveMathTools::showIntersectionLookupDialog(w, g); } },
        { "t-test", 1, [&]() { GraphStatsAndSurfaceFit::showTTestDialog(w); } },
        { "self-deconvolution", 1,
          [&]() { AdvancedSignalProc::showFourierSelfDeconvolveDialog(w, g); } },
        { "histogram", 2, [&]() { ExtraPlotTypes::showHistogramCumulativeDialog(w); } },
        { "2D density", 2, [&]() { ExtraPlotTypes::showDensity2DDialog(w); } },
        { "digitizer", 4, [&]() { GraphDigitizer::showDigitizerDialog(w); } },
        { "axes: reference line", 1,
          [&]() {
              AxesDialog d;
              d.setGraph(g);
              d.exec();
          } },
        { "plot details: Z range", 2,
          [&]() {
              PlotDialog d(true, w);
              d.setMultiLayer(g->multiLayerParent());
              d.exec();
          } },
    };
    for (const Case &c : cases) {
        int boxes = 0;
        QStringList lost;
        runDialog228(c.open, [&](QDialog *dlg) {
            for (QDoubleSpinBox *sb : dlg->findChildren<QDoubleSpinBox *>()) {
                if (sb->maximum() < 1e12 || sb->decimals() < 3)
                    continue;
                ++boxes;
                sb->setEnabled(true);
                for (double v : { 2.5e-7, 123456789.125, 3.25e10 }) {
                    sb->setValue(v);
                    if (sb->value() != v)
                        lost << QStringLiteral("%1 became %2").arg(v).arg(sb->value());
                }
                sb->findChild<QLineEdit *>()->setText(QStringLiteral("3.5e-7"));
                sb->interpretText();
                if (sb->value() != 3.5e-7)
                    lost << QStringLiteral("typed 3.5e-7 became %1").arg(sb->value());
                // leaving the box without an edit does not round the value to the digits shown
                sb->setValue(1.0 / 3e7);
                sb->interpretText();
                if (sb->value() != 1.0 / 3e7)
                    lost << QStringLiteral("rounded to the digits shown");
            }
            dlg->reject();
        });
        check228(boxes == c.boxes && lost.isEmpty(),
                 qPrintable(QStringLiteral("228u: %1: %2 boxes, %3")
                                    .arg(QLatin1String(c.name)).arg(boxes).arg(joined228(lost))));
    }

    auto accept = [](QDialog *dlg) { dlg->accept(); };
    // The default end points are the first and the last point: the result is zero there.
    int before = g->curves();
    runDialog228([&]() { CurveMathTools::showSubtractLineDialog(w, g); }, accept);
    QwtPlotCurve *res = g->curves() == before + 1 ? g->curve(before) : nullptr;
    check228(res && res->dataSize() == 21 && std::fabs(res->y(0)) < 1e-15
                     && std::fabs(res->y(20)) < 1e-15 && std::fabs(res->y(10) - 5e-9) < 1e-15,
             "228u: subtracting the line through the end points left them off zero");

    before = g->curves();
    runDialog228([&]() { CurveMathTools::showNormalizeDialog(w, g); }, [](QDialog *dlg) {
        const QList<QComboBox *> combos = dlg->findChildren<QComboBox *>();
        combos[0]->setCurrentIndex(1);
        combos[1]->setCurrentIndex(combos[1]->count() - 1);
        dlg->findChild<QDoubleSpinBox *>()->setValue(5e-7);
        dlg->accept();
    });
    res = g->curves() == before + 1 ? g->curve(before) : nullptr;
    check228(res && res->dataSize() == 21 && std::fabs(res->y(5) - 1.0) < 1e-9
                     && std::fabs(res->y(0) - y[0] / y[5]) < 1e-9,
             "228u: normalizing at the reference X 5e-7 used another X");

    // Editing the label of a reference line keeps its value.
    Graph::ReferenceLineSpec line;
    line.value = 3.5e-9;
    line.label = QStringLiteral("limit228");
    g->addReferenceLine(line);
    {
        AxesDialog d;
        d.setGraph(g);
        for (QLineEdit *e : d.findChildren<QLineEdit *>())
            if (e->text() == line.label)
                e->setText(QStringLiteral("Limit 2"));
        d.updatePlot();
    }
    const QVector<Graph::ReferenceLineSpec> lines = g->referenceLines();
    check228(lines.size() == 1 && lines[0].label == QLatin1String("Limit 2")
                     && lines[0].value == 3.5e-9,
             "228u: editing the label of a reference line changed its value");

    // The dialog of the line itself: OK without a new value keeps the value, a text that is no
    // number is reported.
    g->removeReferenceLine(0);
    line.value = 1234.56789012345;
    g->addReferenceLine(line);
    const Graph::ReferenceLineSpec before228 = g->referenceLines().last();
    int said = runDialog228([&]() { g->editReferenceLineDialog(0); },
                            [](QDialog *d) { d->accept(); }).size();
    check228(said == 0 && g->referenceLines()[0].value == before228.value,
             "228u: OK in the reference line dialog changed the line");
    said = runDialog228([&]() { g->editReferenceLineDialog(0); }, [](QDialog *d) {
               d->findChild<QLineEdit *>()->setText(QStringLiteral("12a"));
               d->accept();
           }).size();
    check228(said == 1 && g->referenceLines()[0].value == before228.value,
             "228u: a wrong value in the reference line dialog gave no message");

    // Peak Analyzer: the centres in its table are the start values of the fit. With seconds
    // since 1970 on X, 6 digits put every peak outside the data.
    QVector<double> px, py;
    for (int i = 0; i <= 400; ++i) {
        px << 1.7e9 + i;
        py << 10.0 * std::exp(-0.5 * std::pow((i - 123) / 8.0, 2));
    }
    Graph *pg = plot228(w, table228(w, QStringLiteral("Peak228"), { px, py }));
    w->activateSubWindow(pg->multiLayerParent());
    pump228(20);
    double centre = 0.0, split = 0.0;
    runDialog228([&]() {
        w->showPeakAnalyzerDialog(0);
        pump228(100);
        for (QDialog *d : w->findChildren<QDialog *>())
            for (QTableWidget *peaks : d->findChildren<QTableWidget *>())
                if (peaks->rowCount() > 0 && peaks->columnCount() == 6 && peaks->item(0, 1)) {
                    centre = peaks->item(0, 1)->text().toDouble();
                    for (QDoubleSpinBox *box : d->findChildren<QDoubleSpinBox *>())
                        if (box->value() == 3.67) { // split of a doublet
                            box->setValue(5e-7);
                            split = box->value();
                        }
                    d->close();
                    break;
                }
        pump228(20);
    });
    check228(std::fabs(centre - (1.7e9 + 123)) < 8.0,
             qPrintable(QStringLiteral("228u: peak table: centre %1").arg(centre, 0, 'g', 15)));
    check228(split == 5e-7, "228u: a doublet split of 5e-7 became another value");

    // "Edit value" of the mini toolbar of a reference line.
    line.value = 3.5e-9;
    g->updateReferenceLine(0, line);
    GraphMiniToolbar bar;
    QString shown;
    runDialog228([&]() {
        bar.popupForReferenceLine(g, 0, QPoint(50, 50));
        QMetaObject::invokeMethod(&bar, "onRefLineEditValue");
    }, [&](QDialog *d) {
        if (auto *box = d->findChild<QLineEdit *>()) {
            shown = box->text();
            box->setText(QStringLiteral("4.5e-9"));
        }
        d->accept();
    });
    check228(shown == QLatin1String("3.5e-09") && g->referenceLines()[0].value == 4.5e-9,
             qPrintable(QStringLiteral("228u: mini toolbar: reference line %1 became %2")
                                .arg(shown).arg(g->referenceLines()[0].value)));
}

// 228v: error bars dialog. A percentage that is no number is reported, not taken as 0 %; the
// standard error leaves masked rows out, as the standard deviation does.
void errorBars228(ApplicationWindow *w)
{
    Table *t = table228(w, QStringLiteral("Err228"),
                        { { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 },
                          { 10, 12, 11, 13, 12, 11, 10, 12, 13, 500 } });
    t->column(1)->setMasked(9);
    Graph *g = plot228(w, t);
    auto run = [&](int button, const QString &text, QStringList *messages) {
        const int cols = t->numCols();
        *messages = runDialog228([&]() {
            ErrDialog d(w);
            QObject::connect(&d, SIGNAL(options(const QString &, int, const QString &, int)), w,
                             SLOT(defineErrorBars(const QString &, int, const QString &, int)));
            QObject::connect(&d, SIGNAL(options(const QString &, const QString &, int)), w,
                             SLOT(defineErrorBars(const QString &, const QString &, int)));
            d.setCurveNames(g->analysableCurvesList());
            QList<MyWidget *> tables = { t };
            d.setSrcTables(&tables);
            for (QRadioButton *b : d.findChildren<QRadioButton *>())
                if (b->text().contains(button == 0 ? QStringLiteral("(%)") : QStringLiteral("(SE)")))
                    b->setChecked(true);
            for (QLineEdit *e : d.findChildren<QLineEdit *>())
                if (!qobject_cast<QComboBox *>(e->parentWidget()))
                    e->setText(text);
            d.add();
        });
        return t->numCols() == cols + 1 ? t->column(cols) : nullptr;
    };
    QStringList messages;
    for (const char *bad : { "2,5", "abc", "", "-3" }) {
        Column *c = run(0, QString::fromLatin1(bad), &messages);
        check228(!c && messages.size() == 1,
                 qPrintable(QStringLiteral("228v: percentage '%1': %2 message(s)")
                                    .arg(QLatin1String(bad)).arg(messages.size())));
    }
    for (const char *good : { "5", "5%", "2.5+2.5" }) {
        Column *c = run(0, QString::fromLatin1(good), &messages);
        check228(c && messages.isEmpty() && std::fabs(c->valueAt(1) - 0.6) < 1e-12,
                 qPrintable(QStringLiteral("228v: percentage '%1'").arg(QLatin1String(good))));
    }
    Column *se = run(1, QString(), &messages);
    check228(se && std::fabs(se->valueAt(0) - 0.376796) < 1e-6 && se->isInvalid(9),
             qPrintable(QStringLiteral("228v: standard error %1 instead of 0.3768")
                                .arg(se ? se->valueAt(0) : -1.0)));
}

// 228w: "0,1" typed for a number is no list whose last element counts.
void commaLists228(ApplicationWindow *w)
{
    QVector<double> x, y;
    for (int i = 0; i < 64; ++i) {
        x << i * 0.1;
        y << std::sin(2 * M_PI * x.last());
    }
    Table *t = table228(w, QStringLiteral("Comma228"), { x, y });
    Graph *g = plot228(w, t);
    const int windows = w->windowsList().size();
    auto edits = [](QWidget *d) {
        QList<QLineEdit *> out;
        for (QLineEdit *e : d->findChildren<QLineEdit *>())
            if (!qobject_cast<QComboBox *>(e->parentWidget())
                && !qobject_cast<QAbstractSpinBox *>(e->parentWidget()))
                out << e;
        return out;
    };
    auto report = [](const char *name, int n) {
        check228(n == 1, qPrintable(QStringLiteral("228w: %1: '0,5' gave %2 message(s)")
                                            .arg(QLatin1String(name)).arg(n)));
    };
    const QString bad = QStringLiteral("0,5");
    {
        FFTDialog d(FFTDialog::onGraph, w);
        d.setGraph(g);
        edits(&d).first()->setText(bad);
        report("FFT", runDialog228([&]() { d.accept(); }).size());
    }
    check228(w->windowsList().size() == windows, "228w: an FFT ran with a wrong interval");
    for (int type = 0; type < 3; ++type) {
        for (int limit = 0; limit < 2; ++limit) {
            FunctionDialog d(w);
            d.setGraph(g);
            auto *box = d.findChildren<QComboBox *>().first();
            for (QComboBox *c : d.findChildren<QComboBox *>())
                if (c->count() == 3 && !c->isEditable())
                    box = c;
            box->setCurrentIndex(type);
            emit box->activated(type);
            const auto *pages = d.findChild<QStackedWidget *>();
            const QList<QLineEdit *> e = edits(pages->widget(type));
            const int first = type == 0 ? 0 : 1; // after the name of the parameter
            if (e.size() != first + 2) {
                check228(false, "228w: function dialog setup");
                return;
            }
            d.findChild<QTextEdit *>()->setText(QStringLiteral("x"));
            for (QComboBox *c : d.findChildren<QComboBox *>())
                if (c->isEditable())
                    c->setEditText(QStringLiteral("t"));
            e[first]->setText(limit == 0 ? bad : QStringLiteral("0"));
            e[first + 1]->setText(limit == 1 ? bad : QStringLiteral("10"));
            const int curves = g->curves();
            report("function", runDialog228([&]() { d.apply(); }).size());
            check228(g->curves() == curves, "228w: a function curve with a wrong range");
        }
    }
    for (int limit = 0; limit < 2; ++limit) {
        IntDialog d(w);
        d.setGraph(g);
        edits(&d)[limit]->setText(bad);
        report("integration", runDialog228([&]() { d.accept(); }).size());
    }
    for (int limit = 0; limit < 6; ++limit) {
        SurfaceDialog d(w);
        d.setFunction(QStringLiteral("x+y"));
        int emitted = 0;
        QObject::connect(&d, &SurfaceDialog::options, [&]() { ++emitted; });
        d.setLimits(0, 1.23456789, 0, 2e9 + 1, 0, 3);
        check228(edits(&d)[1]->text() == QLatin1String("1.23456789")
                         && edits(&d)[3]->text() == QLatin1String("2000000001"),
                 "228w: surface dialog: limits shown with 6 digits");
        edits(&d)[limit]->setText(bad);
        report("surface", runDialog228([&]() { d.accept(); }).size());
        check228(emitted == 0, "228w: a surface with wrong limits");
    }
    {
        Plot3DDialog d(w);
        const QStringList axis = { QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("5"),
                                   QStringLiteral("5"), QStringLiteral("0") };
        d.setScales(axis + axis + axis);
        QStringList sent;
        QObject::connect(&d, &Plot3DDialog::updateScale,
                         [&](int, const QStringList &l) { sent = l; });
        const QList<QLineEdit *> e = edits(d.findChild<QTabWidget *>()->widget(0));
        for (int limit = 0; limit < 2; ++limit) {
            e[0]->setText(limit == 0 ? bad : QStringLiteral("0"));
            e[1]->setText(limit == 1 ? bad : QStringLiteral("10"));
            report("3D scale", runDialog228([&]() { d.updatePlot(); }).size());
            check228(sent.isEmpty(), "228w: a 3D scale with wrong limits");
            sent.clear();
        }
        e[0]->setText(QStringLiteral("1.0000001"));
        e[1]->setText(QStringLiteral("1.0000009"));
        runDialog228([&]() { d.updatePlot(); });
        check228(sent.value(0) == QLatin1String("1.0000001")
                         && sent.value(1) == QLatin1String("1.0000009"),
                 "228w: 3D scale limits cut to 6 digits");

        // Sizes of bars and points, tick lengths: a wrong text was taken as 0.
        int emitted = 0;
        QObject::connect(&d, &Plot3DDialog::updateBars, [&]() { ++emitted; });
        QObject::connect(&d, &Plot3DDialog::updatePoints, [&]() { ++emitted; });
        QObject::connect(&d, &Plot3DDialog::updateTickLength, [&]() { ++emitted; });
        d.initPointsOptionsStack();
        d.showPointsTab(5, false);
        d.showBarsTab(0.5);
        d.setAxesLabels(QStringList{ QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z") });
        d.setAxesTickLengths(QStringList{ QStringLiteral("1"), QStringLiteral("1"),
                                          QStringLiteral("1"), QStringLiteral("1"),
                                          QStringLiteral("1"), QStringLiteral("1") });
        auto *tabs = d.findChild<QTabWidget *>();
        int pages = 0;
        for (int page = 0; page < tabs->count(); ++page) {
            const QString title = tabs->tabText(page).remove(QLatin1Char('&'));
            QLineEdit *box = nullptr;
            if (title == Plot3DDialog::tr("Bars"))
                box = edits(tabs->widget(page)).value(0);
            else if (title == Plot3DDialog::tr("Points"))
                box = edits(tabs->widget(page)->findChild<QStackedWidget *>()->currentWidget())
                              .value(0);
            else if (title == Plot3DDialog::tr("&Axis").remove(QLatin1Char('&')))
                box = edits(tabs->widget(page)).value(1);
            if (!box)
                continue;
            ++pages;
            tabs->setCurrentIndex(page);
            for (const QString &text : { QStringLiteral("0.75"), QStringLiteral("x"), bad }) {
                emitted = 0;
                box->setText(text);
                const int said = runDialog228([&]() { d.updatePlot(); }).size();
                const bool good = text == QLatin1String("0.75");
                check228(said == (good ? 0 : 1) && emitted == (good ? 1 : 0),
                         qPrintable(QStringLiteral("228w: 3D page %1, '%2': %3 message(s), %4")
                                            .arg(title, text).arg(said).arg(emitted)));
            }
            // A wrong text left on a page is reported from every page (suite 236e): correct it.
            box->setText(QStringLiteral("0.75"));
            d.updatePlot();
        }
        check228(pages == 3, "228w: a page of the 3D dialog is missing");
    }
}

// 228x: exponential fits start from the data, whatever the time scale, and say so when the start
// values or the result are unusable.
void expDecay228(ApplicationWindow *w)
{
    auto edits = [](ExpDecayDialog *d) { return d->findChildren<QLineEdit *>(); };
    for (int terms : { 1, -1, 2, 3 }) {
        for (double tau : { 1e-13, 1.0, 1e3 }) {
            QVector<double> x, y;
            for (int i = 0; i <= 200; ++i) {
                x << i * tau / 40;
                const double u = x.last() / tau;
                double v = 1.0 + 1e-6 * std::sin(37.0 * i);
                if (terms == -1)
                    v += 0.01 * std::exp(u);
                else
                    v += 5.0 * std::exp(-u) + (terms > 1 ? 3.0 * std::exp(-8.0 * u) : 0.0);
                if (terms == 3)
                    v += 2.0 * std::exp(-60.0 * u);
                y << v;
            }
            Table *t = table228(w, QStringLiteral("Decay228"), { x, y });
            Graph *g = plot228(w, t);
            ExpDecayDialog d(terms, w);
            d.setGraph(g);
            const QStringList messages = runDialog228([&]() { d.fit(); });
            const QList<QLineEdit *> e = edits(&d);
            QVector<double> times;
            for (int i = 0; i < qMax(1, terms); ++i)
                times << e[i]->text().toDouble() / tau;
            std::sort(times.begin(), times.end());
            const QVector<double> want = terms == 2 ? QVector<double>{ 0.125, 1.0 }
                    : terms == 3 ? QVector<double>{ 1.0 / 60, 0.125, 1.0 }
                                 : QVector<double>{ 1.0 };
            bool ok = messages.isEmpty();
            for (int i = 0; i < want.size(); ++i)
                ok = ok && std::fabs(times[i] / want[i] - 1.0) < 0.02;
            QStringList got;
            for (QLineEdit *f : e)
                got << f->text();
            check228(ok, qPrintable(QStringLiteral("228x: %1 term(s), time scale %2: %3 %4")
                                            .arg(terms).arg(tau).arg(joined228(got))
                                            .arg(joined228(messages))));
        }
    }

    QVector<double> x, y;
    for (int i = 0; i <= 100; ++i) {
        x << i * 50.0;
        y << 1.0 + 5.0 * std::exp(-x.last() / 1000.0);
    }
    Graph *g = plot228(w, table228(w, QStringLiteral("Decay228"), { x, y }));
    ExpDecayDialog d(1, w);
    d.setGraph(g);
    const int curves = g->curves();
    for (int field = 0; field < 4; ++field) {
        const QString good = edits(&d)[field]->text();
        for (const char *bad : { "abc", "", "2,5", "0" }) {
            if (field > 0 && QLatin1String(bad) == QLatin1String("0"))
                continue; // only the time cannot be zero
            edits(&d)[field]->setText(QString::fromLatin1(bad));
            const QStringList messages = runDialog228([&]() { d.fit(); });
            check228(messages.size() == 1 && g->curves() == curves
                             && edits(&d)[field]->text() == QLatin1String(bad),
                     qPrintable(QStringLiteral("228x: field %1 '%2': %3 message(s), now '%4'")
                                        .arg(field).arg(QLatin1String(bad)).arg(messages.size())
                                        .arg(edits(&d)[field]->text())));
        }
        edits(&d)[field]->setText(good);
    }
    // A start value the solver cannot leave (every exp(-x/t) is 0): no "result".
    edits(&d)[0]->setText(QStringLiteral("0.001"));
    const QStringList messages = runDialog228([&]() { d.fit(); });
    check228(messages.size() == 1, "228x: a fit without a usable decay time gave no message");
    edits(&d)[0]->setText(QStringLiteral("500"));
    check228(runDialog228([&]() { d.fit(); }).isEmpty()
                     && std::fabs(edits(&d)[0]->text().toDouble() - 1000.0) < 1.0,
             "228x: a typed start value is not used");
}

// 228z: Global Curve Fit. The formula and the parameter list belong to <Custom Formula>; with a
// built-in model they only show it.
void globalFitFields228(ApplicationWindow *w)
{
    Graph *g = samplePlot228(w, QStringLiteral("Global228"))->activeGraph();
    g->multiLayerParent()->askOnCloseEvent(false);
    bool builtIn = true, custom = false, back = true;
    runDialog228([&]() { NonLinearFit::showGlobalFitDialog(w, g); }, [&](QDialog *dlg) {
        QComboBox *model = dlg->findChild<QComboBox *>();
        const QList<QLineEdit *> e = dlg->findChildren<QLineEdit *>();
        auto editable = [&]() { return e[0]->isEnabled() || e[1]->isEnabled(); };
        builtIn = editable();
        model->setCurrentIndex(0);
        custom = e[0]->isEnabled() && e[1]->isEnabled();
        model->setCurrentIndex(2);
        back = editable();
        dlg->reject();
    });
    check228(!builtIn && custom && !back,
             "228z: the formula of a built-in model looks editable but is ignored");
}

// 228y: a dialog whose graph or worksheet disappears (a script closes the window) closes too.
void dialogLosesWindow228(ApplicationWindow *w)
{
    struct Case
    {
        const char *name;
        std::function<QDialog *(Graph *, Table *)> make;
        bool usesTable;
    };
    const QVector<Case> cases = {
        { "FFT", [w](Graph *g, Table *) {
             auto *d = new FFTDialog(FFTDialog::onGraph, w); d->setGraph(g); return d; }, false },
        { "FFT of a worksheet", [w](Graph *, Table *t) {
             auto *d = new FFTDialog(FFTDialog::onTable, w); d->setTable(t); return d; }, true },
        { "FFT filter", [w](Graph *g, Table *) {
             auto *d = new FilterDialog(FFTFilter::LowPass, w); d->setGraph(g); return d; }, false },
        { "smoothing", [w](Graph *g, Table *) {
             auto *d = new SmoothCurveDialog(1, w); d->setGraph(g); return d; }, false },
        { "data set", [w](Graph *g, Table *) {
             auto *d = new DataSetDialog(QStringLiteral("Curve: "), w);
             d->setGraph(g); d->setOperationType(QStringLiteral("fitLinear")); return d; }, false },
        { "integration", [w](Graph *g, Table *) {
             auto *d = new IntDialog(w); d->setGraph(g); return d; }, false },
        { "exponential fit", [w](Graph *g, Table *) {
             auto *d = new ExpDecayDialog(1, w); d->setGraph(g); return d; }, false },
        { "function", [w](Graph *g, Table *) {
             auto *d = new FunctionDialog(w); d->setGraph(g); return d; }, false },
        { "rename", [w](Graph *g, Table *) {
             auto *d = new RenameWindowDialog(w); d->setWidget(g->multiLayerParent()); return d; },
          false },
        { "arrow", [w](Graph *g, Table *) {
             ArrowMarker arrow;
             g->addArrow(&arrow);
             auto *m = dynamic_cast<ArrowMarker *>(g->arrow(g->lineMarkerKeys().last()));
             return new LineDialog(m, w); }, false },
        { "error bars", [w](Graph *g, Table *) {
             auto *d = new ErrDialog(w); d->setCurveNames(g->analysableCurvesList());
             d->setSrcTables(w->tableList()); return d; }, true },
        { "plot associations", [w](Graph *g, Table *) {
             auto *d = new AssociationsDialog(w); d->setGraph(g);
             d->initTablesList(w->tableList(), 0); return d; }, true },
    };
    for (const Case &c : cases) {
        Table *t = table228(w, QStringLiteral("Lose228"), { { 1, 2, 3, 4, 5 }, { 1, 3, 2, 5, 4 } });
        Graph *g = plot228(w, t);
        QPointer<QDialog> d = c.make(g, t);
        d->show();
        pump228(20);
        QPointer<QUndoStack> undo = t->d_future_table->undoStack();
        w->closeWindow(c.usesTable ? static_cast<MyWidget *>(t) : g->multiLayerParent());
        if (undo)
            undo->clear(); // a closed worksheet lives on in its Undo step
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        pump228(20);
        check228(!d || !d->isVisible(),
                 qPrintable(QStringLiteral("228y: %1 dialog stays open").arg(QLatin1String(c.name))));
        delete d.data();
    }
}

// 228aa: numbers that cannot be read are reported and nothing is computed from them.
void unreadableNumbers228(ApplicationWindow *w)
{
    QVector<double> x, y;
    for (int i = 0; i <= 200; ++i) {
        x << i * 0.1;
        y << 10.0 * std::exp(-0.5 * std::pow((x.last() - 6.0) / 0.8, 2))
                        + 6.0 * std::exp(-0.5 * std::pow((x.last() - 13.0) / 0.9, 2)) + 1.0;
    }
    Graph *g = plot228(w, table228(w, QStringLiteral("Bad228"), { x, y }));

    // Peak Analyzer: the peak table (centre, width) and the anchor points of the baseline.
    struct Case
    {
        int row, column;
        const char *text;
        int messages;
    };
    for (const Case &c : { Case{ 1, 1, "abc", 1 }, Case{ 0, 3, "1,5x", 1 }, Case{ 0, 0, "2,1; 9,x; 18,1", 1 },
                           Case{ 1, 3, "1.5", 0 } }) {
        w->activateSubWindow(g->multiLayerParent());
        const int curves = g->curves(), windows = w->windowsList().size();
        bool found = false;
        const QStringList messages = runDialog228([&]() {
            w->showPeakAnalyzerDialog(0);
            pump228(100);
            QDialog *dlg = nullptr;
            QTableWidget *peaks = nullptr;
            for (QDialog *d : w->findChildren<QDialog *>())
                for (QTableWidget *t : d->findChildren<QTableWidget *>())
                    if (d->isVisible() && t->columnCount() == 6 && t->rowCount() == 2) {
                        dlg = d;
                        peaks = t;
                    }
            if (!dlg)
                return;
            if (c.column > 0) {
                peaks->item(c.row, c.column)->setText(QString::fromLatin1(c.text));
            } else {
                for (QComboBox *box : dlg->findChildren<QComboBox *>())
                    for (int i = 0; i < box->count(); ++i)
                        if (box->itemText(i) == ApplicationWindow::tr("User Anchors (Linear)"))
                            box->setCurrentIndex(i);
                for (QLineEdit *e : dlg->findChildren<QLineEdit *>())
                    if (e->placeholderText().startsWith(QLatin1String("x1,y1")))
                        e->setText(QString::fromLatin1(c.text));
            }
            found = true;
            dlg->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
            pump228(50);
            const bool open = dlg->isVisible();
            check228(open == (c.messages > 0),
                     qPrintable(QStringLiteral("228aa: Peak Analyzer '%1': the dialog is %2")
                                        .arg(QLatin1String(c.text)).arg(open ? "open" : "closed")));
            if (open)
                dlg->reject();
            pump228(20);
        });
        check228(found, "228aa: Peak Analyzer setup");
        check228(messages.size() == c.messages
                         && (c.messages == 0
                             || (g->curves() == curves && w->windowsList().size() == windows)),
                 qPrintable(QStringLiteral("228aa: Peak Analyzer '%1': %2 message(s), %3 new curve(s)")
                                    .arg(QLatin1String(c.text)).arg(messages.size())
                                    .arg(g->curves() - curves)));
    }

    // Implicit / ODR fit: "2,x" as start values.
    for (const char *guess : { "2.0, x", "2.0, 1.5" }) {
        const int windows = w->windowsList().size();
        const bool bad = QByteArray(guess).endsWith('x');
        bool open = false;
        Table *circle = nullptr;
        if (!bad) {
            QVector<double> cx, cy;
            for (int i = 0; i < 40; ++i) {
                cx << 3.0 * std::cos(i * M_PI / 20);
                cy << 2.0 * std::sin(i * M_PI / 20);
            }
            circle = table228(w, QStringLiteral("Circle228"), { cx, cy });
        }
        Graph *target = circle ? plot228(w, circle) : g;
        const int windowsBefore = circle ? w->windowsList().size() : windows;
        const QStringList messages = runDialog228(
                [&]() { NonLinearFit::showImplicitFitDialog(w, target); }, [&](QDialog *d) {
                    d->findChildren<QLineEdit *>().last()->setText(QString::fromLatin1(guess));
                    QTimer::singleShot(0, d, [d, &open]() { // the message needs this timer
                        d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
                        open = d->isVisible();
                        if (open)
                            d->reject();
                    });
                });
        check228(messages.size() == (bad ? 1 : 0) && open == bad
                         && (w->windowsList().size() == windowsBefore) == bad,
                 qPrintable(QStringLiteral("228aa: implicit fit, guesses '%1': %2 message(s): %3")
                                    .arg(QLatin1String(guess)).arg(messages.size())
                                    .arg(joined228(messages))));
    }

    // The line dialog: Apply and OK keep the line and stay open.
    ArrowMarker arrow;
    g->addArrow(&arrow);
    auto *m = dynamic_cast<ArrowMarker *>(g->arrow(g->lineMarkerKeys().last()));
    m->setStartPoint(1.0, 2.0);
    m->setEndPoint(5.0, 6.0);
    for (int unit = 0; unit < 2; ++unit) {
        for (int box = 0; box < 4; ++box) {
            LineDialog d(m, w);
            d.show();
            auto *tabs = d.findChild<QTabWidget *>();
            tabs->setCurrentIndex(tabs->count() - 1);
            auto *units = tabs->currentWidget()->findChild<QComboBox *>();
            units->setCurrentIndex(unit);
            d.displayCoordinates(unit);
            const QList<QLineEdit *> e = tabs->currentWidget()->findChildren<QLineEdit *>();
            for (QLineEdit *edit : e)
                edit->setText(QStringLiteral("3"));
            e[box]->setText(QStringLiteral("4a"));
            const QwtDoublePoint from = m->startPointCoord(), to = m->endPointCoord();
            const QStringList messages = runDialog228([&]() { d.accept(); });
            check228(messages.size() == 1 && d.isVisible() && m->startPointCoord() == from
                             && m->endPointCoord() == to,
                     qPrintable(QStringLiteral("228aa: line dialog, unit %1, box %2: %3 message(s)")
                                        .arg(unit).arg(box).arg(messages.size())));
            if (unit == 0 && box == 3) {
                e[box]->setText(QStringLiteral("0,5"));
                check228(runDialog228([&]() { d.accept(); }).isEmpty() && !d.isVisible()
                                 && m->startPointCoord() == QwtDoublePoint(3, 3)
                                 && m->endPointCoord() == QwtDoublePoint(3, 0.5),
                         "228aa: line dialog: good coordinates were not used");
            }
        }
    }

    // Kissinger: an entry that is no number must not shift the pairs of rate and temperature.
    const QString before = w->logInfo;
    runDialog228([&]() { CurveMathTools::showKissingerDialog(w); }, [](QDialog *d) {
        for (QComboBox *box : d->findChildren<QComboBox *>())
            if (box->findData(2) >= 0 && box->itemText(0).size() > 10)
                box->setCurrentIndex(box->findData(2));
        for (QLineEdit *e : d->findChildren<QLineEdit *>())
            if (e->text() == QLatin1String("100, 200, 400"))
                e->setText(QStringLiteral("100, 2OO, 400, 800"));
            else if (e->text().count(QLatin1Char(',')) == 2)
                e->setText(QStringLiteral("400, 415, 430, 446"));
        d->accept();
    });
    const QString log = w->logInfo.mid(before.size());
    check228(log.contains(QObject::tr("%1 non-finite").arg(1)),
             qPrintable(QStringLiteral("228aa: Kissinger: a wrong rate shifts the pairs: %1").arg(log)));
}

// 228ab: plot commands without a worksheet to plot: a message, never the data of some other
// worksheet of the project.
void plotNeedsWorksheet228(ApplicationWindow *w)
{
    w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
    Table *first = table228(w, QStringLiteral("First228"), { { 1, 2, 3 }, { 10, 20, 30 } });
    Table *second = table228(w, QStringLiteral("Second228"), { { 1, 2, 3 }, { 4, 5, 6 } });
    Matrix *matrix = w->newMatrix(QStringLiteral("Matrix228"), 4, 4);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            matrix->setCell(r, c, r + c);
    Note *note = w->newNote(QStringLiteral("Note228"));
    note->askOnCloseEvent(false);
    Graph3D *surface = w->newPlot3D(QStringLiteral("x+y"), 0, 1, 0, 1, 0, 2);
    surface->askOnCloseEvent(false);
    matrix->askOnCloseEvent(false);

    auto click = [&](MyWidget *active, const std::function<void()> &run, const QString &name,
                     bool mayPlot) {
        w->activateSubWindow(active);
        pump228(20);
        w->statusBar()->clearMessage();
        const int windows = w->windowsList().size();
        bool dialog = false;
        const QStringList messages = runDialog228(run, [&](QDialog *d) {
            dialog = true;
            d->reject();
        });
        pump228(10);
        const bool plotted = w->windowsList().size() != windows;
        const bool said = dialog || !messages.isEmpty()
                || !w->statusBar()->currentMessage().isEmpty();
        check228(plotted ? mayPlot : said,
                 qPrintable(QStringLiteral("228ab: %1 with %2 active: %3")
                                    .arg(name, active->name(),
                                         plotted ? QStringLiteral("plots another window's data")
                                                 : QStringLiteral("does nothing and says nothing"))));
        for (QDialog *d : w->findChildren<QDialog *>())
            if (d->isVisible())
                d->close();
        while (w->windowsList().size() > windows) {
            MyWidget *made = w->windowsList().last();
            made->askOnCloseEvent(false);
            w->closeWindow(made);
        }
    };

    // Every button of the 2D Graphs bar that a matrix or a worksheet leaves enabled.
    auto *bar = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_2DGraphs"));
    check228(bar, "228ab: 2D Graphs bar");
    for (MyWidget *active : { static_cast<MyWidget *>(matrix), static_cast<MyWidget *>(first) }) {
        for (QToolButton *b : bar ? bar->findChildren<QToolButton *>() : QList<QToolButton *>()) {
            w->activateSubWindow(active);
            pump228(20);
            if (!b->isEnabled() || !b->objectName().startsWith(QLatin1String("OriginTb2D_")))
                continue;
            click(active, [b]() { b->click(); }, b->objectName(),
                  active == first || b->objectName() == QLatin1String("OriginTb2D_HeatmapBtn"));
        }
    }
    // The commands behind the menus and the ribbon.
    for (MyWidget *active : { static_cast<MyWidget *>(matrix), static_cast<MyWidget *>(note),
                              static_cast<MyWidget *>(surface) }) {
        for (const char *slot :
             { "plotStackedBars", "plotStackedBars100", "plotStackedHorizontalBars",
               "plotStackedHorizontalBars100", "plotStackedArea", "plotBubble",
               "plotScatterMatrix", "plotGroupedBox", "plotPie", "plot3DRibbon", "plot3DScatter",
               "plot3DTrajectory" })
            click(active, [&]() { QMetaObject::invokeMethod(w, slot); }, QLatin1String(slot),
                  active == matrix && !qstrcmp(slot, "plot3DScatter")); // points of the matrix
    }
    for (const char *slot : { "plot3DWireframe", "plotGrayScale", "plotContour", "plotColorMap" })
        click(first, [&]() { QMetaObject::invokeMethod(w, slot); }, QLatin1String(slot), false);

    // A graph: its own worksheet, as for the other plot buttons.
    Graph *g = plot228(w, second);
    w->plotStackedBars();
    MultiLayer *bars = qobject_cast<MultiLayer *>(w->activeWindow());
    if (bars)
        bars->askOnCloseEvent(false);
    const QString plotted = bars && bars != g->multiLayerParent() && bars->activeGraph()->curves() > 0
            ? bars->activeGraph()->curve(0)->title().text() : QString();
    check228(plotted.startsWith(second->name()),
             qPrintable(QStringLiteral("228ab: stacked bars from the graph of Second228 plot '%1'")
                                .arg(plotted)));
}

// 228ac: toolbar buttons that did nothing or could not be undone as shown.
void toolbarButtons228(ApplicationWindow *w)
{
    auto button = [w](const char *name) {
        return w->findChild<QToolButton *>(QLatin1String(name));
    };
    // Sorting without a selected column says so, like the role buttons beside it.
    Table *t = table228(w, QStringLiteral("Sort228"), { { 3, 1, 2 }, { 6, 5, 4 } });
    w->activateSubWindow(t);
    pump228(300);
    for (const char *name : { "OriginTbCol_SortAscBtn", "OriginTbCol_SortDescBtn" }) {
        w->statusBar()->clearMessage();
        button(name)->click();
        check228(!w->statusBar()->currentMessage().isEmpty() && t->cell(0, 0) == 3.0,
                 qPrintable(QStringLiteral("228ac: %1 without a column says nothing")
                                    .arg(QLatin1String(name))));
    }

    // Side by side in a folder without windows
    Folder *folder = w->current_folder;
    w->addFolder();
    w->changeFolder(folder->folders().last(), true);
    w->statusBar()->clearMessage();
    w->tileWindowsSideBySide();
    check228(!w->statusBar()->currentMessage().isEmpty(),
             "228ac: side by side without a window says nothing");
    w->changeFolder(folder, true);
    w->activateSubWindow(t);
    pump228();

    // Opening a project is no edit of its notes: Undo must not erase them.
    Note *note = w->newNote(QStringLiteral("Undo228"));
    note->askOnCloseEvent(false);
    note->restore({ QStringLiteral("AutoExec\t0"), QStringLiteral("<content>"),
                    QStringLiteral("alpha"), QStringLiteral("beta"), QStringLiteral("</content>") });
    w->activateSubWindow(note);
    pump228();
    check228(!note->textWidget()->document()->isUndoAvailable(),
             "228ac: Undo erases the text of a note that was just opened");
    w->undo();
    check228(note->text() == QLatin1String("alpha\nbeta"),
             "228ac: Undo changed a note nobody edited");

    // One click on Paste Format is one Undo step, however many texts are selected.
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Paste228"));
    Graph *g = ml->activeGraph();
    ml->askOnCloseEvent(false);
    w->activateSubWindow(ml);
    for (int i = 0; i < 3; ++i) {
        Legend text(g->plotWidget());
        text.setText(QStringLiteral("t%1").arg(i));
        text.setFont(QFont(QStringLiteral("Arial"), 10 + 4 * i));
        text.setOriginCoord(1.0 + i, 1.0 + i);
        g->insertTextMarker(&text);
    }
    auto sizes = [&]() {
        QStringList s;
        for (int k : g->textMarkerKeys())
            if (g->textMarker(k)->text().startsWith(QLatin1Char('t')))
                s << QString::number(g->textMarker(k)->font().pointSize());
        return s.join(QLatin1Char(' '));
    };
    auto select = [&](int count) {
        int n = 0;
        for (int k : g->textMarkerKeys())
            if (g->textMarker(k)->text().startsWith(QLatin1Char('t')) && n < count)
                g->setSelectedMarker(k, n++ > 0);
        pump228(20);
    };
    const QString before = sizes();
    select(1);
    button("OriginTbFmt_CopyFormatBtn")->click();
    select(3);
    const int steps = ml->undoStack()->index();
    button("OriginTbFmt_PasteFormatBtn")->click();
    const QString pasted = sizes();
    check228(before == QLatin1String("10 14 18") && pasted == QLatin1String("10 10 10")
                     && ml->undoStack()->index() == steps + 1,
             qPrintable(QStringLiteral("228ac: Paste Format: '%1' -> '%2', %3 Undo step(s)")
                                .arg(before, pasted).arg(ml->undoStack()->index() - steps)));
    ml->undoStack()->undo();
    g = ml->activeGraph();
    check228(sizes() == before, qPrintable(QStringLiteral("228ac: Undo of Paste Format leaves '%1'")
                                                   .arg(sizes())));
}

// 228ad: the cards of the Quick Start guide fit beside the scroll bar of the narrow inspector.
void quickStartFits228(ApplicationWindow *w)
{
    const QSize size = w->size();
    w->resize(1366, 768);
    w->activateSubWindow(w->newMatrix(QStringLiteral("Quick228"), 4, 4));
    pump228(200);
    auto *panel = w->findChild<QWidget *>(QStringLiteral("InspectorQuickStartPanel"));
    auto *scroll = panel ? panel->findChild<QScrollArea *>() : nullptr;
    check228(scroll && scroll->isVisible(), "228ad: setup");
    if (scroll && scroll->isVisible()) {
        // The vertical scroll bar comes and goes with the height of the panel.
        const int visible = scroll->viewport()->width()
                - (scroll->verticalScrollBar()->isVisible()
                           ? 0
                           : scroll->verticalScrollBar()->sizeHint().width());
        check228(scroll->widget()->minimumSizeHint().width() <= visible,
                 qPrintable(QStringLiteral("228ad: the cards are %1 px wide, %2 px are visible")
                                    .arg(scroll->widget()->minimumSizeHint().width()).arg(visible)));
    }
    w->resize(size);
    pump228();
}

// 228ae: a folder and a window may have the same name. The list of the Project Explorer changes
// and removes the row of the window, not the row of the folder.
void folderNamedLikeWindow228(ApplicationWindow *w)
{
    // "F Same | W Table1 | ..."; a row of a window that no longer exists is "stale".
    auto rows = [w]() {
        QStringList s;
        const QList<MyWidget *> windows = w->windowsList();
        for (int i = 0; i < w->lv.topLevelItemCount(); ++i) {
            QTreeWidgetItem *it = w->lv.topLevelItem(i);
            if (it->type() != WindowListItem::WindowType)
                s << QStringLiteral("F ") + it->text(0);
            else if (!windows.contains(static_cast<WindowListItem *>(it)->window()))
                s << QStringLiteral("stale ") + it->text(0);
            else
                s << QStringLiteral("W ") + it->text(0);
        }
        s.sort();
        return s;
    };
    auto cell = [w](int type, int column) {
        for (int i = 0; i < w->lv.topLevelItemCount(); ++i)
            if (w->lv.topLevelItem(i)->type() == type
                && w->lv.topLevelItem(i)->text(0).startsWith(QLatin1String("Same")))
                return w->lv.topLevelItem(i)->text(column);
        return QStringLiteral("no row");
    };
    Folder *root = w->projectFolder();
    w->changeFolder(root, true);
    w->addFolder();
    Folder *folder = root->folders().last();
    w->renameFolder(folder->folderListItem(), 0, QStringLiteral("Same228"));
    check228(folder->name() == QLatin1String("Same228"), "228ae: setup, folder");
    const QStringList start = rows();

    Note *note = w->newNote(QStringLiteral("Same228"));
    note->askOnCloseEvent(false);
    Note *last = w->newNote(QStringLiteral("Last228"));
    last->askOnCloseEvent(false);
    w->changeFolder(root, true); // the folders come first in the list
    const QStringList both = rows();
    check228(note->name() == QLatin1String("Same228") && both.size() == start.size() + 2,
             qPrintable(QStringLiteral("228ae: setup: %1").arg(joined228(both))));

    const QString folderLabel = cell(FolderListItem::FolderType, 4);
    w->setListViewLabel(note->name(), QStringLiteral("My label"));
    w->setListViewDate(note->name(), QStringLiteral("My date"));
    w->setListView(note->name(), QStringLiteral("My view"));
    check228(cell(WindowListItem::WindowType, 4) == QLatin1String("My label")
                     && cell(WindowListItem::WindowType, 3) == QLatin1String("My date")
                     && cell(WindowListItem::WindowType, 2) == QLatin1String("My view")
                     && cell(FolderListItem::FolderType, 4) == folderLabel,
             "228ae: the texts of the window went to the folder");
    w->renameListViewItem(note->name(), QStringLiteral("Same228b"));
    check228(cell(FolderListItem::FolderType, 0) == QLatin1String("Same228")
                     && cell(WindowListItem::WindowType, 0) == QLatin1String("Same228b"),
             "228ae: the folder was renamed with the window");
    w->renameListViewItem(QStringLiteral("Same228b"), note->name());

    // Closing a note, a worksheet
    for (MyWidget *doomed : { static_cast<MyWidget *>(note), static_cast<MyWidget *>(nullptr) }) {
        if (!doomed) {
            doomed = table228(w, QStringLiteral("Same228"), { { 1, 2 }, { 3, 4 } });
            doomed->askOnCloseEvent(false);
            w->changeFolder(root, true);
            check228(rows() == both, "228ae: setup, worksheet");
        }
        w->closeWindow(doomed);
        QStringList left = both;
        left.removeOne(QStringLiteral("W Same228"));
        check228(rows() == left,
                 qPrintable(QStringLiteral("228ae: after closing the window: %1; not: %2")
                                    .arg(joined228(rows()), joined228(left))));
        w->changeFolder(root, true);
        pump228();
    }
    w->deleteFolder(folder);
    w->changeFolder(root, true);
}

// 228ak: a new graph has the axis title font of Preferences, a copy the one of its source.
void axisTitleFamily228(ApplicationWindow *w)
{
    const QString times = QStringLiteral("Times New Roman"), courier = QStringLiteral("Courier New");
    auto families = [](Graph *g) {
        QStringList s;
        for (int a = 0; a < QwtPlot::axisCnt; ++a)
            s << g->axisTitleFont(a).family();
        s.removeDuplicates();
        return s.join(QLatin1Char('|'));
    };
    const QString preset = MultiLayer::newGraphStylePresetId();
    const QFont axes = w->plotAxesFont, numbers = w->plotNumbersFont;
    MultiLayer::setNewGraphStylePresetId(QString());
    Table *t = table228(w, QStringLiteral("Family228"), { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 } });
    Table *other = table228(w, QStringLiteral("Family228b"), { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 } });
    check228(families(plot228(w, t)) == axes.family(), "228ak: factory setting");

    w->plotAxesFont.setFamily(times);
    w->plotNumbersFont.setFamily(courier);
    Graph *g = plot228(w, t);
    check228(families(g) == times,
             qPrintable(QStringLiteral("228ak: new graph: %1").arg(families(g))));
    // Double Y: the fonts of the axes stay
    w->activateSubWindow(t);
    t->selectAll();
    w->plotDoubleY();
    MultiLayer *ml = qobject_cast<MultiLayer *>(w->activeWindow());
    if (ml)
        ml->askOnCloseEvent(false);
    Graph *y2 = ml ? ml->activeGraph() : nullptr;
    check228(y2 && y2 != g && y2->plotWidget()->axisEnabled(QwtPlot::yRight) && families(y2) == times
                     && y2->axisFont(QwtPlot::yRight).family() == courier,
             qPrintable(QStringLiteral("228ak: double Y: %1, numbers %2")
                                .arg(y2 ? families(y2) : QString(),
                                     y2 ? y2->axisFont(QwtPlot::yRight).family() : QString())));
    w->plotAxesFont = axes;
    w->plotNumbersFont = numbers;

    // Duplicate (batch plotting)
    MultiLayer *copy = w->batchCloneGraphToTable(g->multiLayerParent(), other);
    if (copy)
        copy->askOnCloseEvent(false);
    check228(copy && copy->activeGraph() && families(copy->activeGraph()) == times,
             qPrintable(QStringLiteral("228ak: copy: %1")
                                .arg(copy ? families(copy->activeGraph()) : QString())));
    MultiLayer::setNewGraphStylePresetId(preset);
}

//! Settings as they are at the start of a block; put back at its end.
struct SavedSettings228
{
    QMap<QString, QVariant> saved;
    SavedSettings228()
    {
        QSettings &st = ApplicationWindow::getSettings();
        for (const QString &k : st.allKeys())
            saved.insert(k, st.value(k));
    }
    ~SavedSettings228()
    {
        QSettings &st = ApplicationWindow::getSettings();
        st.clear();
        for (auto it = saved.constBegin(); it != saved.constEnd(); ++it)
            st.setValue(it.key(), it.value());
        st.sync();
    }
};

ApplicationWindow *session228()
{
    auto *a = new ApplicationWindow();
    a->applyUserSettings();
    a->confirmClosePlot2D = false;
    a->confirmCloseTable = false;
    return a;
}

QComboBox *comboWith228(QWidget *parent, const QString &item)
{
    for (QComboBox *box : parent->findChildren<QComboBox *>())
        if (box->findText(item) >= 0)
            return box;
    return nullptr;
}

// 228ag: a project that was only opened does not change the defaults for new graphs, and defaults
// chosen in Preferences stay until the user changes them there.
void viewedProject228()
{
    SavedSettings228 restore;
    QSettings &st = ApplicationWindow::getSettings();
    MultiLayer::setNewGraphStylePresetId(QString());
    st.setValue(QStringLiteral("/2DPlots/LastGraphSettings/HasSettings"), false);
    st.sync();
    auto look = [&st]() {
        QStringList s;
        for (const char *k : { "General/AxesLineWidth", "General/Fonts", "Ticks/MajTicksStyle",
                               "Ticks/MinTicksStyle", "Ticks/MajTicksLength" })
            s << st.value(QStringLiteral("/2DPlots/") + QLatin1String(k)).toStringList().join(' ')
                            + st.value(QStringLiteral("/2DPlots/") + QLatin1String(k)).toString();
        return s.join(QStringLiteral("; "));
    };
    auto lastPage = [&st]() {
        return st.value(QStringLiteral("/2DPlots/LastGraphSettings/HasSettings")).toBool()
                ? st.value(QStringLiteral("/2DPlots/LastGraphSettings/PageWidth")).toDouble()
                : 0.0;
    };
    auto slideGraph = [](ApplicationWindow *a) {
        Table *t = table228(a, QStringLiteral("Slide228"), { { 1, 2, 3 }, { 4, 5, 6 } });
        MultiLayer *ml = a->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        pump228();
        ml->applyStylePreset(MultiLayer::StylePresentationSlide28pt);
        pump228();
        return ml;
    };
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("viewed228.sciprj"));
    {
        ApplicationWindow *a = session228();
        a->saveSettings();
        slideGraph(a);
        a->projectname = path;
        check228(a->saveProject(), "228ag: setup, save");
        close228(a);
    }
    for (bool preferences : { false, true }) {
        if (preferences) {
            ApplicationWindow *a = session228();
            {
                ConfigDialog dlg(a);
                dlg.findChild<QSpinBox *>(QStringLiteral("ConfigDefaultFrameLineWidth"))->setValue(3);
                dlg.apply();
            }
            close228(a);
        }
        const QString before = look();
        for (bool close : { false, true }) {
            if (close && preferences)
                continue;
            ApplicationWindow *a = session228();
            check228(a->loadProject(path), "228ag: open");
            pump228();
            const QList<MyWidget *> windows = a->windowsList();
            for (MyWidget *win : windows) {
                if (auto *ml = qobject_cast<MultiLayer *>(win)) {
                    ml->askOnCloseEvent(false);
                    a->activateSubWindow(ml);
                    pump228();
                    if (close)
                        ml->close();
                }
            }
            a->saveSettings();
            close228(a);
            check228(look() == before && lastPage() < 1.0,
                     qPrintable(QStringLiteral("228ag: Preferences used %1, graph closed %2: the "
                                               "defaults became %3, page %4; they were %5")
                                        .arg(preferences).arg(close).arg(look()).arg(lastPage())
                                        .arg(before)));
        }
        // The look of a graph made here is remembered, unless Preferences say otherwise.
        ApplicationWindow *a = session228();
        a->activateSubWindow(slideGraph(a));
        pump228();
        a->saveSettings();
        close228(a);
        check228((look() == before) == preferences,
                 qPrintable(QStringLiteral("228ag: Preferences used %1, new slide graph: %2; before: %3")
                                    .arg(preferences).arg(look(), before)));
        if (!preferences) { // edited after opening: remembered as well
            st.setValue(QStringLiteral("/2DPlots/LastGraphSettings/HasSettings"), false);
            st.sync();
            ApplicationWindow *b = session228();
            check228(b->loadProject(path), "228ag: open");
            for (MyWidget *win : b->windowsList())
                if (auto *ml = qobject_cast<MultiLayer *>(win)) {
                    b->activateSubWindow(ml);
                    ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                }
            pump228();
            b->saveSettings();
            close228(b);
            check228(qAbs(lastPage() - 85.0) < 0.5, "228ag: an edited graph is not remembered");
            st.setValue(QStringLiteral("/2DPlots/LastGraphSettings/HasSettings"), false);
            st.sync();
        }
    }
}

// 228ah: another language in Preferences keeps the other choices of the same visit.
void languageKeepsChoices228()
{
    SavedSettings228 restore;
    const QLocale locale;
    for (const QString &to : { QStringLiteral("ja"), QStringLiteral("en") }) {
        ApplicationWindow *a = session228();
        a->switchToLanguage(to == QLatin1String("ja") ? QStringLiteral("en") : QStringLiteral("ja"));
        a->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        {
            ConfigDialog dlg(a);
            auto pick = [&dlg](const QString &item, int index) {
                QComboBox *box = comboWith228(&dlg, item);
                check228(box, qPrintable(QStringLiteral("228ah: no list with %1").arg(item)));
                if (box)
                    box->setCurrentIndex(index);
                return box;
            };
            if (QComboBox *lang = comboWith228(&dlg, QString::fromUtf8("日本語 (Japanese)"))) {
                lang->setCurrentIndex(a->locales.indexOf(to));
                emit lang->activated(a->locales.indexOf(to));
            }
            dlg.findChild<QComboBox *>(QStringLiteral("ConfigUiStyleCombo"))->setCurrentIndex(1);
            pick(QLocale(QLocale::German).toString(1000.0, 'f', 1), 2);
            pick(ConfigDialog::tr("Scientific (e)"), 1);
            pick(ConfigDialog::tr("Vertical drop lines"), 0);
            QList<QComboBox *> ticks;
            for (QComboBox *box : dlg.findChildren<QComboBox *>())
                if (box->count() == 4 && box->itemText(2) == ConfigDialog::tr("In & Out"))
                    ticks << box;
            check228(ticks.size() == 2, "228ah: setup, ticks");
            for (QComboBox *box : ticks)
                box->setCurrentIndex(1);
            dlg.apply();
            // After Apply the dialog shows the same choices in the new language.
            check228(dlg.findChild<QComboBox *>(QStringLiteral("ConfigUiStyleCombo"))->currentIndex() == 1
                             && comboWith228(&dlg, ConfigDialog::tr("Scientific (e)"))->currentIndex() == 1
                             && ticks[0]->currentIndex() == 1 && ticks[1]->currentIndex() == 1,
                     "228ah: the dialog shows other choices after Apply");
        }
        pump228();
        check228(a->appLanguage == to, "228ah: the language was not changed");
        check228(a->uiStyleName() == QLatin1String("torigraph"), "228ah: the UI style is lost");
        check228(QLocale().decimalPoint() == QLatin1Char(','), "228ah: the decimal separator is lost");
        check228(a->d_default_numeric_format == 'e', "228ah: the numeric format is lost");
        check228(a->defaultCurveStyle == Graph::Line, "228ah: the curve style is lost");
        check228(a->majTicksStyle == 1 && a->minTicksStyle == 1, "228ah: the tick styles are lost");
        close228(a);
        QLocale::setDefault(locale);
    }
}

// 228ai: Preferences change the open 3D graphs only where a 3D option was changed.
void plot3DOptions228(ApplicationWindow *w)
{
    const bool ortho = w->orthogonal3DPlots;
    Graph3D *g = w->newPlot3D(QStringLiteral("x+y"), 0, 1, 0, 1, 0, 2);
    g->askOnCloseEvent(false);
    g->setOrtho(!ortho);
    g->setSmoothMesh(!w->smooth3DMesh);
    g->setAutoscale(!w->autoscale3DPlots);
    auto smooth = [](Graph3D *plot) {
        return !plot->saveToString(QString()).contains(QLatin1String("SmoothMesh\t0"));
    };
    auto state = [g, smooth]() {
        return QStringLiteral("%1 %2 %3").arg(g->isOrthogonal()).arg(smooth(g)).arg(g->autoscale());
    };
    const QString before = state();
    pump228();
    w->savedProject();
    {
        ConfigDialog dlg(w);
        dlg.apply();
    }
    pump228();
    check228(state() == before && w->saved,
             qPrintable(QStringLiteral("228ai: OK without a change: %1 -> %2").arg(before, state())));
    {
        ConfigDialog dlg(w);
        for (QCheckBox *box : dlg.findChildren<QCheckBox *>())
            if (box->text() == ConfigDialog::tr("O&rthogonal"))
                box->toggle();
        dlg.apply();
        check228(w->orthogonal3DPlots == !ortho && g->isOrthogonal() == !ortho && state() == before,
                 "228ai: the option is not applied, or others are");
        w->savedProject();
        for (QCheckBox *box : dlg.findChildren<QCheckBox *>())
            if (box->text() == ConfigDialog::tr("O&rthogonal"))
                box->toggle();
        dlg.apply();
    }
    check228(g->isOrthogonal() == ortho && smooth(g) == !w->smooth3DMesh && !w->saved,
             "228ai: a changed option: not applied, or the project is not marked as modified");
    w->savedProject();
}

// 228aj: damaged numeric formats in the settings; files that belong to a private settings file.
void damagedSettings228()
{
    SavedSettings228 restore;
    QSettings &st = ApplicationWindow::getSettings();
    for (const char *bad : { "99999999999999", "-5" }) {
        st.setValue(QStringLiteral("/General/DecimalDigits"), QLatin1String(bad));
        st.setValue(QStringLiteral("/General/DefaultNumericFormat"), QLatin1String(bad));
        ApplicationWindow *a = session228();
        check228(a->d_decimal_digits >= 0 && a->d_decimal_digits <= 16
                         && strchr("feEgG", a->d_default_numeric_format)
                         && a->d_default_numeric_format,
                 qPrintable(QStringLiteral("228aj: '%1' gives %2 digits, format %3")
                                    .arg(QLatin1String(bad)).arg(a->d_decimal_digits)
                                    .arg(int(a->d_default_numeric_format))));
        close228(a);
    }
    for (const char *key : { "General/DockWindows", "General/OriginStyleDockWindows" })
        check228(SettingsTransfer::isPersonalKey(QLatin1String(key)),
                 qPrintable(QStringLiteral("228aj: %1 is exported").arg(QLatin1String(key))));
    if (UsageLog *log = UsageLog::instance())
        check228(QFileInfo(log->filePath()).absolutePath()
                         == QFileInfo(QString::fromLocal8Bit(qgetenv("TORIGRAPH_SETTINGS_INI")))
                                    .absolutePath(),
                 qPrintable(QStringLiteral("228aj: usage log of a private profile: %1")
                                    .arg(log->filePath())));
}

Graph3D *surface241(ApplicationWindow *w)
{
    Graph3D *g = w->newPlot3D(QStringLiteral("sin(x)*cos(y)"), -5, 5, -5, 5, -1, 1);
    g->resize(900, 640);
    w->activateSubWindow(g);
    pump228();
    return g;
}

// 241a: a picture of a 3D graph has the size of the graph at every resolution (600 dpi was cut to
// 3200 pixels, but still marked 600 dpi), and JPEG and BMP are never transparent, i.e. black.
void pictures3D241(ApplicationWindow *w)
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    Graph3D *g = surface241(w);
    const double widthMm = g->sp->width() * 25.4 / 96.0;
    check228(g->sp->width() > 512, "241a: the 3D window is too small for the test");
    for (int dpi : { 72, 300, 600, 1200 }) {
        const QString file = dir.filePath(QStringLiteral("d%1.png").arg(dpi));
        check228(g->exportImageChecked(file, 100, false, nullptr, dpi), "241a: export");
        const QImage im(file);
        const double mm = im.width() * 1000.0 / im.dotsPerMeterX();
        check228(std::fabs(mm - widthMm) < 0.6,
                 qPrintable(QStringLiteral("241a: %1 dpi: %2 mm instead of %3").arg(dpi).arg(mm).arg(widthMm)));
    }
    g->setColors(Qt::black, Qt::black, Qt::black, Qt::black, QColor(255, 255, 200), Qt::black);
    for (const char *suffix : { "jpg", "bmp", "png", "tif" }) {
        const QString file = dir.filePath(QStringLiteral("t.") + QLatin1String(suffix));
        check228(g->exportImageChecked(file, 100, true), "241a: transparent export");
        const QColor corner = QImage(file).pixelColor(2, 2);
        const bool opaque = QByteArray(suffix) == "jpg" || QByteArray(suffix) == "bmp";
        check228(opaque ? corner == QColor(Qt::white) : corner.alpha() == 0,
                 qPrintable(QStringLiteral("241a: background of %1: %2").arg(QLatin1String(suffix),
                                                                           corner.name(QColor::HexArgb))));
    }

    // On a slide: the size of the window, at 300 dpi.
    ToriGraphPptx::SlideItem item;
    QString err;
    check228(ToriGraphPptx::buildSlideItem(w, g, &item, &err), "241a: slide item");
    check228(std::fabs(item.widthHm / 100.0 - widthMm) < 0.6, "241a: size on the slide");
    const int png = item.previewBytes.indexOf("\x89PNG");
    const int width = png < 0 ? 0 : qFromBigEndian<int>(item.previewBytes.constData() + png + 16);
    check228(width == qRound(g->sp->width() * 300.0 / 96.0),
             qPrintable(QStringLiteral("241a: %1 pixels on the slide").arg(width)));
    g->askOnCloseEvent(false);
    w->closeWindow(g);
}

// 241b: the export dialog says that a 3D picture cannot have the chosen resolution, and "*.eps"
// gives a PDF and a message, as for 2D graphs (software OpenGL wrote an empty page).
void export3D241(ApplicationWindow *w)
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    Graph3D *g = surface241(w);
    QString info300, info600;
    const QStringList messages = runDialog228([&]() { QMetaObject::invokeMethod(w, "exportGraph"); },
                                              [&](QDialog *d) {
        auto *dlg = qobject_cast<ImageExportDialog *>(d);
        check228(dlg, "241b: export dialog");
        if (!dlg)
            return d->reject();
        dlg->selectFilter(QStringLiteral("*.png"));
        dlg->setResolution(300);
        info300 = dlg->infoText();
        dlg->setResolution(600);
        info600 = dlg->infoText();
        dlg->setDirectory(dir.path());
        dlg->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(QStringLiteral("s.eps"));
        d->accept();
    });
    const int real = qRound(3200.0 / g->sp->width() * 96.0);
    const QString notice = Graph3D::tr("The 3D picture gets %1 dpi instead of %2 (3D graphs: 72 to 600 "
                                       "dpi, at most 3200 pixels on the longer side).")
                                   .arg(real).arg(600);
    check228(info600.contains(notice) && !info300.contains(QLatin1String("3200")),
             qPrintable(QStringLiteral("241b: size text: ") + info600));
    check228(messages == QStringList{ ApplicationWindow::tr(
                     "Output in postscript format is not available for Qt5, using PDF") },
             qPrintable(QStringLiteral("241b: messages: ") + joined228(messages)));
    check228(dir.entryList(QDir::Files) == QStringList{ QStringLiteral("s.pdf") },
             qPrintable(QStringLiteral("241b: files: ") + joined228(dir.entryList(QDir::Files))));
    g->askOnCloseEvent(false);
    w->closeWindow(g);
}

//! Dialogs open as for a user while this exists.
struct Interactive228
{
    const QVariant before = qApp->property("torigraph_noninteractive");
    Interactive228() { qApp->setProperty("torigraph_noninteractive", false); }
    ~Interactive228() { qApp->setProperty("torigraph_noninteractive", before); }
};

//! Presses a button of the open message box or dialog.
void press228(QWidget *dialog, QDialogButtonBox::StandardButton which)
{
    if (auto *box = qobject_cast<QMessageBox *>(dialog))
        box->button(QMessageBox::StandardButton(int(which)))->click();
    else if (auto *buttons = dialog->findChild<QDialogButtonBox *>())
        buttons->button(which)->click();
}

// 228al: File > Import of a file without data says so once and goes on. The message was opened in
// the constructor of the sheet, whose event filter then ran on the half built window.
void importOfUnreadableFile228(ApplicationWindow *w)
{
    QTemporaryDir dir;
    const QStringList files = { dir.filePath(QStringLiteral("zero.csv")),
                                dir.filePath(QStringLiteral("missing.csv")),
                                dir.filePath(QStringLiteral("zero.unknown")) };
    for (int i : { 0, 2 })
        QFile(files.at(i)).open(QIODevice::WriteOnly);
    Interactive228 interactive;
    const int windows = w->windowsList().size();
    for (const QString &file : files) {
        QStringList messages;
        QTimer answer;
        QObject::connect(&answer, &QTimer::timeout, [&]() {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                messages << box->windowTitle() + QStringLiteral(": ") + box->text();
                box->reject();
            }
        });
        answer.start(100);
        if (file.endsWith(QLatin1String(".csv")))
            w->importASCII({ file }, ImportASCIIDialog::NewTables, QStringLiteral(","), 0, true,
                           false, false, true, QLocale::c());
        else
            check228(!w->open(file), "228al: File > Open found data in an empty file");
        check228(messages.size() == 1
                         && messages.at(0).startsWith(ApplicationWindow::tr("ASCII Import Failed"))
                         && messages.at(0).contains(QFileInfo(file).fileName()),
                 qPrintable(QStringLiteral("228al: messages: ") + joined228(messages)));
    }
    pump228();
    check228(w->windowsList().size() == windows, "228al: a failed import left a window");
}

// 228am: Find without a match in a folder that has no subfolder.
void findWithoutSubfolder228(ApplicationWindow *w)
{
    w->changeFolder(w->projectFolder(), true);
    w->folders.setCurrentItem(w->projectFolder()->folderListItem());
    w->find(QStringLiteral("zzz"), true, true, true, false, true, true);
    w->addFolder();
    Folder *folder = w->projectFolder()->folders().last();
    w->changeFolder(folder, true);
    Table *t = w->newTable(QStringLiteral("Deep228"), 2, 2);
    w->find(QStringLiteral("zzz"), true, true, true, false, true, true);
    w->folders.setCurrentItem(w->projectFolder()->folderListItem());
    w->changeFolder(w->projectFolder(), true);
    w->find(QStringLiteral("Deep228"), true, false, false, false, true, true);
    pump228();
    check228(w->current_folder == folder, "228am: the window in the subfolder was not found");
    w->closeWindow(t);
    w->changeFolder(w->projectFolder(), true);
    w->folders.setCurrentItem(w->projectFolder()->folderListItem());
}

// 228an: a vertical cursor watches every layer of its graph. A layer that is deleted before the
// layer of the cursor must not reach it with the last events of its canvas.
void verticalCursorOutlived228(ApplicationWindow *w)
{
    for (const bool wholeGraph : { false, true }) {
        MultiLayer *ml = samplePlot228(w, QStringLiteral("VCur228"));
        ml->addLayer();
        Graph *second = ml->layer(2);
        VerticalCursorTool *tool = VerticalCursorTool::attachCursor(w, second);
        pump228();
        if (!wholeGraph) {
            ml->setActiveGraph(ml->layer(1));
            ml->removeLayer();
            pump228();
            check228(ml->layers() == 1 && second->activeTool() == tool,
                     "228an: the cursor of the other layer is gone");
            tool->setCursorX(0.4);
        }
        ml->askOnCloseEvent(false);
        ml->close();
        pump228();
    }
}

// 228ao: Cancel at "Strain Unit Check" takes the graph made for the analysis away without asking.
void strainUnitCancel228(ApplicationWindow *w)
{
    const auto dialogs = { &CurveMathTools::showTensileYieldDialog,
                           &CurveMathTools::showWorkHardeningDialog };
    const bool confirm = w->confirmClosePlot2D;
    w->confirmClosePlot2D = true;
    for (auto showDialog : dialogs) {
        Table *t = w->newTable(QStringLiteral("PE228"), 40, 2);
        t->setColName(0, QStringLiteral("Strain"));
        t->setColName(1, QStringLiteral("Stress"));
        for (int r = 0; r < 40; ++r) { // a polymer: E fits neither unit
            t->setCell(r, 0, 0.25 * r);
            t->setCell(r, 1, r <= 8 ? 5.0 * r : 52.0 - 12.0 * std::exp(-0.125 * (r - 8)));
        }
        w->activateSubWindow(t);
        pump228();
        const int windows = w->windowsList().size();
        QStringList seen;
        {
            Interactive228 interactive;
            QTimer answer;
            QObject::connect(&answer, &QTimer::timeout, [&]() {
                QWidget *d = QApplication::activeModalWidget();
                if (!d)
                    return;
                seen << (seen.size() < 2 ? QString() : QStringLiteral("extra question: "))
                                + d->windowTitle();
                if (seen.size() == 1) {
                    press228(d, QDialogButtonBox::Ok);
                } else if (seen.size() == 2) {
                    press228(d, QDialogButtonBox::Cancel);
                } else if (auto *box = qobject_cast<QMessageBox *>(d)) {
                    box->buttons().value(1)->click(); // Hide
                }
            });
            answer.start(100);
            showDialog(w);
        }
        pump228();
        check228(seen.size() == 2 && seen.at(1) == QObject::tr("Strain Unit Check"),
                 qPrintable(QStringLiteral("228ao: dialogs: ") + joined228(seen)));
        check228(w->windowsList().size() == windows, "228ao: the graph for the analysis is left");
        t->askOnCloseEvent(false);
        t->close();
        pump228();
    }
    w->confirmClosePlot2D = confirm;
}

// 228ap: a graph can be deleted while the editor of a text placed just now is open.
void newTextEditorOutlived228(ApplicationWindow *w)
{
    PythonAutomationServer srv(w);
    auto openEditor = [](MultiLayer *ml) {
        Graph *g = ml->activeGraph();
        const QString before = ml->captureUndoSnapshot();
        Legend *text = g->newLegend(QStringLiteral(" "));
        for (int id : g->textMarkerKeys()) {
            if (g->textMarker(id) != text)
                continue;
            if (auto *ed = CanvasInlineTextEditor::openForLegendOrText(
                        g, id, -1, QRect(g->mapToGlobal(QPoint(90, 90)), QSize(60, 24)))) {
                ed->setNewTextAnnotation(before);
            }
        }
        pump228();
        return CanvasInlineTextEditor::activeEditor() != nullptr;
    };
    for (const char *method : { "app.close_window", "app.new_project" }) {
        MultiLayer *ml = samplePlot228(w, QStringLiteral("NewText228"));
        check228(openEditor(ml), "228ap: setup (no editor)");
        int changes = 0; // of the dying graph (its window has lost its members by then)
        QObject::connect(ml->activeGraph(), &Graph::modifiedGraph, [&changes]() { ++changes; });
        const QJsonObject res = srv.handleRpcRequest(
                { { "jsonrpc", "2.0" },
                  { "id", 1 },
                  { "method", method },
                  { "params", QJsonObject{ { method[4] == 'c' ? "name" : "force",
                                             method[4] == 'c' ? QJsonValue(ml->name())
                                                              : QJsonValue(true) } } } });
        check228(res.contains(QStringLiteral("result")), "228ap: the graph was not closed");
        check228(!CanvasInlineTextEditor::activeEditor(), "228ap: the editor outlived its graph");
        pump228();
        check228(changes == 0, "228ap: the graph was changed while it was deleted");
    }
    // Quitting right after saving: the main window goes with the editor open.
    ApplicationWindow *second = window228(QStringLiteral("en"));
    check228(openEditor(samplePlot228(second, QStringLiteral("NewText228"))), "228ap: setup 2");
    close228(second);
    check228(!CanvasInlineTextEditor::activeEditor(), "228ap: the editor outlived the window");
}

// 228aq: a script cannot delete windows while a dialog or a menu is open, or during an import that
// shows its progress: the code that waits there goes on with the window. Everything else works.
void scriptDuringDialog228(ApplicationWindow *w)
{
    PythonAutomationServer srv(w);
    auto call = [&srv](const char *method, const QJsonObject &params = QJsonObject()) {
        const QJsonObject res = srv.handleRpcRequest({ { "jsonrpc", "2.0" },
                                                       { "id", 1 },
                                                       { "method", method },
                                                       { "params", params } });
        return res.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt();
    };
    MultiLayer *ml = samplePlot228(w, QStringLiteral("Busy228"));
    const QPointer<MultiLayer> graph(ml);
    const QJsonObject closeIt{ { "name", ml->name() } };
    int checks = 0;
    auto whileBusy = [&](const char *when) {
        auto expect = [when](bool ok, const char *what) {
            check228(ok, qPrintable(QStringLiteral("228aq (%1): %2").arg(when, what)));
        };
        ++checks;
        expect(call("app.close_window", closeIt) == -32003, "app.close_window was not refused");
        if (!graph)
            return;
        expect(call("app.undo") == -32003, "app.undo was not refused");
        expect(call("app.open_project", { { "path", "none.sciprj" } }) == -32003,
               "app.open_project was not refused");
        expect(call("app.new_project", { { "force", true } }) == -32003,
               "app.new_project was not refused");
        expect(call("app.list_windows") == 0 && call("gui.tree") == 0, "reading was refused");
        expect(call("table.create", { { "rows", 2 }, { "cols", 2 } }) == 0,
               "a new sheet was refused");
    };
    {
        QMessageBox box(w);
        QTimer::singleShot(100, &box, [&]() {
            whileBusy("dialog");
            box.reject();
        });
        box.exec();
    }
    if (graph) {
        QMenu menu(w);
        menu.addAction(QStringLiteral("x"));
        QTimer::singleShot(100, &menu, [&]() {
            whileBusy("menu");
            menu.close();
        });
        menu.exec(w->mapToGlobal(QPoint(200, 200)));
    }
    if (graph) {
        QTimer::singleShot(0, w, [&]() { whileBusy("import"); });
        w->setStatusBarText(QStringLiteral("Spreadsheet 1 / 2"));
    }
    check228(checks == 3, "228aq: setup");
    // The gadgets write to the status bar while they work: nothing else may run in between.
    if (graph) {
        bool ran = false;
        QTimer::singleShot(0, w, [&ran]() { ran = true; });
        VerticalCursorTool *tool = VerticalCursorTool::attachCursor(w, graph->activeGraph());
        tool->setCursorX(2.0);
        RoiGadgetTool::attachGadget(w, graph->activeGraph(), RoiGadgetTool::RegionStats);
        check228(!ran, "228aq: events ran while a gadget was at work");
        pump228();
        check228(ran, "228aq: setup 2");
        check228(call("app.close_window", closeIt) == 0 && !graph,
                 "228aq: the window cannot be closed afterwards");
    }
}

// 228ar: a data file dropped on a graph or on the welcome card is imported. The drop goes through
// QApplication, as a real one: Qt gives it to the widget that accepted the drag.
void fileDropped228(ApplicationWindow *w)
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("drop.csv"));
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write("X,Y1,Y2\n1,2,3\n2,4,5\n3,6,9\n");
    }
    QMimeData mime;
    mime.setUrls({ QUrl::fromLocalFile(path) });
    auto drop = [&mime](QWidget *on) {
        const QPoint p = on->rect().center();
        QDragEnterEvent enter(p, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(on, &enter);
        QDropEvent ev(p, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(on, &ev);
        return enter.isAccepted() && ev.isAccepted();
    };
    w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false); // the style with the card
    PythonAutomationServer srv(w);
    srv.handleRpcRequest({ { "jsonrpc", "2.0" },
                           { "id", 1 },
                           { "method", "app.new_project" },
                           { "params", QJsonObject{ { "force", true } } } });
    pump228();
    auto *card = w->findChild<QWidget *>(QStringLiteral("CenterWelcomeHubCard"));
    check228(card && card->isVisible(), "228ar: setup (no welcome card)");
    if (card)
        check228(drop(card), "228ar: the welcome card refused the file");
    pump228();
    const int windows = w->windowsList().size();
    check228(windows == 1, "228ar: the file dropped on the welcome card was not imported");
    w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);

    MultiLayer *ml = samplePlot228(w, QStringLiteral("Drop228"));
    const int undoSteps = w->project()->undoStack()->count();
    check228(drop(ml), "228ar: the graph refused the file");
    pump228();
    check228(w->windowsList().size() == windows + 3 && ml->layer(1)->curves() == 3,
             "228ar: the file dropped on the graph gave no curves");
    check228(w->project()->undoStack()->count() == undoSteps + 1, "228ar: more than one Undo step");
}

//! Shows the page with the given (translated) title.
QWidget *showTab240(QWidget *dialog, const QString &title)
{
    for (QTabWidget *tabs : dialog->findChildren<QTabWidget *>())
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->tabText(i) == title) {
                tabs->setCurrentIndex(i);
                return tabs->widget(i);
            }
    return nullptr;
}

// 240a: labels of a text axis that no column gives (group names of a box plot, typed categories)
// stay when something else is changed in the Axes dialog.
void axisNamesStay240(ApplicationWindow *w)
{
    table228(w, QStringLiteral("Aaa240"), { { 1, 2, 3 }, { 4, 5, 6 } }); // first in the column list
    Table *t = table228(w, QStringLiteral("Heat240"),
                        { { 5, 6, 7, 5, 4, 6 }, { 8, 9, 7, 8, 10, 9 } });
    t->setColName(0, QStringLiteral("asRolled"));
    t->setColName(1, QStringLiteral("T6"));
    for (int c = 0; c < 2; ++c)
        t->setColPlotDesignation(c, SciDAVis::Y);
    Table *words = w->newTable(QStringLiteral("Words240"), 2, 1);
    words->setColumnType(0, SciDAVis::ColumnMode::Text);
    words->setText(0, 0, QStringLiteral("one"));
    words->setText(1, 0, QStringLiteral("two"));
    const QString wordColumn = words->colName(0);
    const int bottom = QwtPlot::xBottom;
    auto ticks = [](Graph *g, int axis) {
        const auto *sd = dynamic_cast<const QwtTextScaleDraw *>(g->plotWidget()->axisScaleDraw(axis));
        return sd ? sd->labelsList().join(QLatin1Char('|')) : QString();
    };
    auto shown = [&](Graph *g) { return ticks(g, bottom); };
    auto box = [&](const QString &name) {
        MultiLayer *ml = w->newGraph(name);
        ml->askOnCloseEvent(false);
        ml->activeGraph()->plotBoxDiagram(
                t, { QStringLiteral("Heat240_asRolled"), QStringLiteral("Heat240_T6") });
        w->activateSubWindow(ml);
        pump228();
        return ml->activeGraph();
    };
    auto typed = [&](const QString &) {
        Graph *g = plot228(w, table228(w, QStringLiteral("Typed240"), { { 1, 2 }, { 4, 5 } }));
        g->setCategoryLabels(bottom, { QStringLiteral("asRolled"), QStringLiteral("T6") });
        return g;
    };
    const QString names = QStringLiteral("asRolled|T6");
    int n = 0;
    for (const std::function<Graph *(const QString &)> &make :
         { std::function<Graph *(const QString &)>(box), std::function<Graph *(const QString &)>(typed) }) {
        Graph *g = make(QStringLiteral("Box240"));
        const QString source = g->axisFormatInfo(bottom);
        check228(shown(g) == names,
                 qPrintable(QStringLiteral("240a: setup, labels %1").arg(shown(g))));
        const char *steps[] = { "OK on Title", "OK on Tick Labels", "axis title", "axis colour",
                                "labels off", "labels on" };
        for (int step = 0; step < 6; ++step) {
            AxesDialog d;
            d.setParent(w, Qt::Dialog);
            d.setGraph(g);
            d.show();
            showTab240(&d, step == 0 || step == 2 ? AxesDialog::tr("Title")
                                                  : AxesDialog::tr("Tick Labels"));
            if (step == 2)
                for (QTextEdit *e : d.findChildren<QTextEdit *>())
                    if (e->isVisible())
                        e->setPlainText(QStringLiteral("Heat treatment"));
            if (step == 3)
                d.findChild<ColorButton *>(QStringLiteral("AxesDialogAxisColor"))
                        ->setColor(QColor(200, 0, 0));
            if (step >= 4)
                for (QGroupBox *b : d.findChildren<QGroupBox *>())
                    if (b->title() == AxesDialog::tr("Show Labels"))
                        b->setChecked(step == 5);
            const QStringList messages = runDialog228([&]() { d.updatePlot(); });
            pump228(20);
            const bool on = g->hasTickLabelsOnAxis(bottom);
            check228(messages.isEmpty() && shown(g) == names && g->axisFormatInfo(bottom) == source
                             && on == (step != 4),
                     qPrintable(QStringLiteral("240a: graph %1, %2: labels %3 (%4) from '%5', "
                                               "messages: %6")
                                        .arg(n).arg(QLatin1String(steps[step]), shown(g))
                                        .arg(on ? "on" : "off")
                                        .arg(g->axisFormatInfo(bottom), joined228(messages))));
        }
        check228(g->axisTitle(bottom).contains(QLatin1String("Heat treatment")),
                 "240a: the axis title was not set");
        check228(g->axisColor(bottom) == QColor(200, 0, 0), "240a: the axis colour was not set");

        // Choosing a column still works, also on an axis that shows numbers.
        for (int qwtAxis : { int(QwtPlot::yLeft), bottom }) {
            AxesDialog d;
            d.setParent(w, Qt::Dialog);
            d.setGraph(g);
            d.show();
            showTab240(&d, AxesDialog::tr("Tick Labels"));
            QComboBox *column = comboWith228(&d, wordColumn);
            check228(column && column->currentIndex() == -1,
                     "240a: the dialog shows a column that does not give the labels");
            if (!column)
                break;
            if (qwtAxis == QwtPlot::yLeft) {
                d.findChild<QListWidget *>(QStringLiteral("AxesDialogAxisTitlesList"))
                        ->setCurrentRow(1);
                QComboBox *type = comboWith228(&d, AxesDialog::tr("Text from table"));
                type->setCurrentIndex(type->findText(AxesDialog::tr("Text from table")));
                emit type->activated(type->currentIndex());
                check228(column->currentIndex() == 0, "240a: no column is offered");
            }
            column->setCurrentIndex(column->findText(wordColumn));
            const QStringList messages = runDialog228([&]() { d.updatePlot(); });
            check228(messages.isEmpty()
                             && g->axisFormatInfo(qwtAxis) == wordColumn
                             && ticks(g, qwtAxis) == QLatin1String("one|two"),
                     qPrintable(QStringLiteral("240a: column on axis %1: '%2' from '%3', messages: %4")
                                        .arg(qwtAxis)
                                        .arg(ticks(g, qwtAxis), g->axisFormatInfo(qwtAxis),
                                             joined228(messages))));
        }
        ++n;
    }
}

// 240b: a click in the object list on an object of another layer highlights that object, and
// Delete removes it.
void objectListOtherLayer240(ApplicationWindow *w)
{
    Table *t = table228(w, QStringLiteral("Tree240"), { { 1, 2, 3 }, { 2, 4, 3 }, { 9, 7, 8 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::LineSymbols);
    ml->askOnCloseEvent(false);
    w->activateSubWindow(ml);
    pump228();
    ml->addInsetLayer(ml->activeGraph());
    pump228();
    GraphInspectorDock *dock = w->graphInspectorDock();
    dock->show();
    dock->setCollapsedRail(false);
    dock->setTargetMultiLayer(ml, true);
    pump228();
    QTreeWidget *tree = dock->objectTree();
    // layer (1, 2), text of the row
    auto find = [tree](int layer, const QString &text) {
        QTreeWidgetItem *found = nullptr;
        QTreeWidgetItem *top = tree->topLevelItem(0)->child(layer - 1);
        for (QTreeWidgetItemIterator it(top); *it; ++it) {
            if (*it == tree->topLevelItem(0)->child(layer))
                break;
            if ((*it)->text(0) == text) {
                found = *it;
                break;
            }
        }
        return found;
    };
    auto click = [&](int layer, const QString &text) {
        QTreeWidgetItem *item = find(layer, text);
        check228(item, qPrintable(QStringLiteral("240b: no row '%1' in layer %2").arg(text).arg(layer)));
        if (!item)
            return;
        tree->scrollToItem(item);
        const QPoint p = tree->visualItemRect(item).center();
        for (QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease }) {
            QMouseEvent e(type, p, tree->viewport()->mapToGlobal(p), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                          Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(), &e);
        }
        pump228(150);
        QTreeWidgetItem *now = tree->currentItem();
        check228(now && now == find(layer, text) && tree->selectedItems().size() == 1,
                 qPrintable(QStringLiteral("240b: click on '%1' of layer %2 highlights '%3'")
                                    .arg(text).arg(layer).arg(now ? now->text(0) : QString())));
    };
    auto state = [ml]() {
        QStringList s;
        for (Graph *g : ml->layersList())
            s << QStringLiteral("%1%2").arg(g->curves()).arg(g->hasLegend() ? "L" : "-");
        return s.join(QLatin1Char(' '));
    };
    QStringList curves;
    for (QTreeWidgetItemIterator it(tree->topLevelItem(0)->child(0)); *it; ++it)
        if ((*it)->parent() && (*it)->parent()->text(0).startsWith(
                    GraphInspectorDock::tr("Curves (%1)").arg(2)))
            curves << (*it)->text(0);
    curves = curves.mid(0, 2);
    check228(curves.size() == 2, "240b: setup, curves");
    if (curves.size() < 2)
        return;
    const QString legend = GraphInspectorDock::tr("Legend");
    const QString header = GraphInspectorDock::tr("Curves (%1)").arg(2);
    ml->layer(1)->newLegend();
    ml->layer(2)->newLegend();
    dock->refreshAll();
    pump228();
    const QString before = state();
    auto pressDelete = [&]() {
        QKeyEvent e(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
        QApplication::sendEvent(tree, &e);
        pump228(150);
    };
    // A group row stands for no object: Delete does nothing.
    click(1, legend);
    click(2, curves[0]);
    click(1, header);
    pressDelete();
    check228(state() == before, qPrintable(QStringLiteral("240b: Delete on a group row: %1 -> %2")
                                                   .arg(before, state())));
    click(2, legend);
    click(1, curves[1]);
    click(2, curves[0]);
    click(1, curves[0]);
    pressDelete();
    Graph *g = ml->layer(1);
    check228(g->curves() == 1 && g->hasLegend() && ml->layer(2)->curves() == 2
                     && g->curve(0)->title().text().contains(curves[1]),
             qPrintable(QStringLiteral("240b: Delete removed another object: %1 -> %2")
                                .arg(before, state())));
}

PlotDialog *plotDetails240(ApplicationWindow *w, MultiLayer *ml)
{
    w->activateSubWindow(ml);
    auto *pd = new PlotDialog(true, w);
    pd->setAttribute(Qt::WA_DeleteOnClose);
    pd->setMultiLayer(ml);
    pd->selectCurve(0);
    pd->show();
    pump228();
    return pd;
}

// 240c: Plot Details, Symbol: white is a fill colour like any other.
void whiteFill240(ApplicationWindow *w)
{
    Graph *g = plot228(w, table228(w, QStringLiteral("White240"), { { 1, 2, 3 }, { 4, 6, 5 } }));
    const QColor edge(200, 0, 0);
    QwtSymbol s(QwtSymbol::Ellipse, QBrush(edge), QPen(edge), QSize(9, 9));
    g->curve(0)->setSymbol(s);
    QPointer<PlotDialog> pd = plotDetails240(w, g->multiLayerParent());
    showTab240(pd, PlotDialog::tr("Symbol"));
    auto *fill = pd->findChild<ColorButton *>(QStringLiteral("PlotDialogSymbolFillColor"));
    check228(fill && fill->isVisible() && fill->isEnabled(), "240c: setup");
    for (const QColor &c : { QColor(255, 255, 0), QColor(Qt::white), QColor(254, 254, 254) }) {
        fill->setColor(c);
        emit fill->changed(c);
        QMetaObject::invokeMethod(pd, "acceptParams", Qt::DirectConnection);
        const QwtSymbol now = g->curve(0)->symbol();
        check228(now.brush().color().rgb() == c.rgb() && now.pen().color().rgb() == edge.rgb(),
                 qPrintable(QStringLiteral("240c: fill %1 gives %2, edge %3")
                                    .arg(c.name(), now.brush().color().name(),
                                         now.pen().color().name())));
    }
    pd->close();
    pump228();
}

// 240d: OK on the Break tab without a break leaves the axis on autoscale; a break that is there
// is still removed.
void breakTabKeepsAutoscale240(ApplicationWindow *w)
{
    Table *t = table228(w, QStringLiteral("Break240"), { { 1, 2, 3 }, { 2, 9, 5 } });
    Graph *g = plot228(w, t);
    const int left = QwtPlot::yLeft;
    auto breakTab = [&](bool touch) {
        AxesDialog d;
        d.setParent(w, Qt::Dialog);
        d.setGraph(g);
        d.show();
        showTab240(&d, AxesDialog::tr("Break"));
        for (QListWidget *l : d.findChildren<QListWidget *>())
            if (l->isVisible())
                l->setCurrentRow(1);
        if (touch)
            for (QCheckBox *b : d.findChildren<QCheckBox *>())
                if (b->text() == AxesDialog::tr("Enable Axis Break"))
                    b->setChecked(!b->isChecked());
        d.updatePlot();
        pump228(20);
    };
    auto top = [&]() { return g->plotWidget()->axisScaleDiv(left)->upperBound(); };
    auto put = [&](double v) {
        t->column(1)->setValueAt(0, v);
        emit t->modifiedData(t, t->colName(1));
        pump228(200);
    };
    breakTab(false);
    put(50.0);
    check228(top() >= 50.0,
             qPrintable(QStringLiteral("240d: after OK on Break the axis ends at %1, data at 50")
                                .arg(top())));
    breakTab(true);
    check228(g->axisBreak(left).enabled, "240d: setup, break");
    breakTab(true);
    check228(!g->axisBreak(left).enabled && !g->axisBreakSuspended(left),
             "240d: the break was not removed");
    Graph::AxisBreakSpec outside; // kept until the range contains it
    outside.enabled = true;
    outside.breakFrom = 200.0;
    outside.breakTo = 300.0;
    g->setAxisBreak(left, outside);
    check228(g->axisBreakSuspended(left), "240d: setup, waiting break");
    breakTab(false);
    check228(g->axisBreakSuspended(left), "240d: OK on Break dropped a waiting break");
}

// 240e: Arrange Layers: an inset follows its layer at once, as it does when the graph is opened
// again; the size of the inset itself can be typed too.
void insetFollowsLayer240(ApplicationWindow *w)
{
    Graph *g = plot228(w, table228(w, QStringLiteral("Inset240"), { { 1, 2, 3, 4 }, { 4, 6, 5, 7 } }));
    MultiLayer *ml = g->multiLayerParent();
    Graph *inset = ml->addInsetLayer(g);
    pump228();
    auto text = [](const QRect &r) {
        return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
    };
    for (int layer = 1; layer <= 2; ++layer) {
        const QRect start = ml->layer(layer)->geometry();
        ml->setActiveGraph(ml->layer(layer));
        LayerDialog d(w);
        d.setMultiLayer(ml);
        d.show();
        auto *width = d.findChild<QSpinBox *>(QStringLiteral("LayerDialogLayerGeoW"));
        auto *height = d.findChild<QSpinBox *>(QStringLiteral("LayerDialogLayerGeoH"));
        width->setValue(start.width() * 7 / 10);
        height->setValue(start.height() * 6 / 10);
        QMetaObject::invokeMethod(&d, "accept", Qt::DirectConnection);
        pump228();
        const QRect host = ml->layer(1)->geometry(), child = ml->layer(2)->geometry();
        check228(ml->layer(layer)->width() == start.width() * 7 / 10
                         && ml->layer(layer)->height() == start.height() * 6 / 10,
                 qPrintable(QStringLiteral("240e: layer %1 is %2").arg(layer)
                                    .arg(text(ml->layer(layer)->geometry()))));
        check228(host.contains(child), qPrintable(QStringLiteral("240e: inset %1 outside its layer %2")
                                                          .arg(text(child), text(host))));
        const QString saved = ml->captureUndoSnapshot();
        ml->restoreSnapshotInPlace(w, saved);
        pump228();
        check228(ml->layer(1)->geometry() == host && ml->layer(2)->geometry() == child,
                 qPrintable(QStringLiteral("240e: layer %1: %2 and inset %3 come back as %4 and %5")
                                    .arg(layer).arg(text(host), text(child),
                                                    text(ml->layer(1)->geometry()),
                                                    text(ml->layer(2)->geometry()))));
    }
    Q_UNUSED(inset);
}

// 240f: Plot Details, Box/Whiskers: a typed coefficient counts also when another tab is in front
// at the moment it is applied.
void boxCoefficient240(ApplicationWindow *w)
{
    Table *t = table228(w, QStringLiteral("Coef240"), { { 5, 6, 7, 5, 4, 6 } });
    t->setColPlotDesignation(0, SciDAVis::Y);
    MultiLayer *ml = w->newGraph(QStringLiteral("CoefBox240"));
    ml->askOnCloseEvent(false);
    ml->activeGraph()->plotBoxDiagram(t, { t->colName(0) });
    auto curve = [ml]() { return dynamic_cast<BoxCurve *>(ml->activeGraph()->curve(0)); };
    check228(curve(), "240f: setup");
    if (!curve())
        return;
    curve()->setBoxRange(BoxCurve::SD, 1.0);
    curve()->setWhiskersRange(BoxCurve::SE, 1.0);
    QPointer<PlotDialog> pd = plotDetails240(w, ml);
    QWidget *page = showTab240(pd, PlotDialog::tr("Box/Whiskers"));
    QList<QDoubleSpinBox *> boxes;
    for (QDoubleSpinBox *b : page->findChildren<QDoubleSpinBox *>())
        if (b->isVisible() && b->value() == 1.0)
            boxes << b;
    check228(boxes.size() == 2, "240f: setup, two coefficients");
    if (boxes.size() == 2) {
        boxes[0]->setValue(2.5);
        boxes[1]->setValue(1.5);
        showTab240(pd, PlotDialog::tr("Percentile"));
        pump228(400);
        check228(curve()->boxRange() == 2.5 && curve()->whiskersRange() == 1.5
                         && curve()->boxRangeType() == BoxCurve::SD
                         && curve()->whiskersRangeType() == BoxCurve::SE,
                 qPrintable(QStringLiteral("240f: typed 2.5 and 1.5, got %1 and %2")
                                    .arg(curve()->boxRange()).arg(curve()->whiskersRange())));
    }
    pd->close();
    pump228();
}

//! Runs the blocks of one suite in a window of each language.
int run228(int suite, ApplicationWindow *mw,
           const std::function<void(ApplicationWindow *, const QString &)> &blocks)
{
    g228Failures = 0;
    g228Suite = suite;
    if (!mw)
        return 1;

    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    const QString previousLanguage = mw->appLanguage;
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    for (const QString &lang : { QStringLiteral("ja"), QStringLiteral("en") }) {
        ApplicationWindow *w = window228(lang);
        blocks(w, lang);
        close228(w);
    }

    mw->switchToLanguage(previousLanguage);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);

    if (g228Failures == 0)
        std::cout << "[PASS] Suite " << suite << " passed.\n";
    return g228Failures == 0 ? 0 : 1;
}

} // namespace

// The blocks are shared out among three suites, which can run at the same time.
int runSuite228ReviewGuiWidgets(ApplicationWindow *mw)
{
    return run228(228, mw, [](ApplicationWindow *w, const QString &lang) {
        if (lang == QLatin1String("ja")) {
            japaneseTexts228(w);
            japaneseMessages228(w);
            untranslated228();
            wordSenses228();
        } else {
            FilterDialog d(FFTFilter::BandBlock, w);
            check228(labels228(&d).contains(QStringLiteral("Subtract DC Offset")),
                     "228f: DC offset label misspelt");
        }
        toolbarIcons228(w, lang);
        dataMenu228(w);
        digitizer228(w, lang);
        guideCheckBox228(w);
        usageTabs228(w, lang);
        recalcBadge228(w, lang);
        pageSize228(w);
        pageZoomFollowsWindow228(w);
        miniToolbarStaleChecks228(w);
        inspectorUndo228(w);
        presetUndoZoom228(w);
        textIsNotTex228(w);
        peakFitUndo228(w);
        menuOutlivesCommand228(w);
        dataValueBoxes228(w);
        errorBars228(w);
        commaLists228(w);
        if (lang == QLatin1String("en")) { // no texts in them
            colorAlpha228(w);
            findWithoutSubfolder228(w);
            verticalCursorOutlived228(w);
            newTextEditorOutlived228(w);
            scriptDuringDialog228(w);
            fileDropped228(w);
        }
    });
}

int runSuite240ReviewGuiDialogs(ApplicationWindow *mw)
{
    return run228(240, mw, [](ApplicationWindow *w, const QString &lang) {
        expDecay228(w);
        globalFitFields228(w);
        resultSheetBehind228(w);
        tallDialogs228(w);
        unreadableNumbers228(w);
        plot3DOptions228(w);
        axisNamesStay240(w);
        objectListOtherLayer240(w);
        whiteFill240(w);
        breakTabKeepsAutoscale240(w);
        insetFollowsLayer240(w);
        boxCoefficient240(w);
        if (lang == QLatin1String("en")) { // sessions of their own
            viewedProject228();
            languageKeepsChoices228();
            damagedSettings228();
        }
    });
}

int runSuite241ReviewGuiPlotButtons(ApplicationWindow *mw)
{
    return run228(241, mw, [](ApplicationWindow *w, const QString &lang) {
        plotNeedsWorksheet228(w);
        toolbarButtons228(w);
        quickStartFits228(w);
        folderNamedLikeWindow228(w);
        axisTitleFamily228(w);
        if (lang == QLatin1String("en")) // no texts in it
            dialogLosesWindow228(w);
        pictures3D241(w);
        export3D241(w);
        importOfUnreadableFile228(w);
        strainUnitCancel228(w);
    });
}
