#include "ole_test_common.h"
#include "ColorButton.h"
#include "ColorHistory.h"
#include "PenWidget.h"
#include "Plot.h"
#include "SymbolBox.h"

#include <qwt_plot_layout.h>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QListView>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 129: dialogs and colors (graph operation improvements,
// docs/ToriGraph_グラフ操作改善候補_2026-12-07.md, items 1, 4, 7, 11, 12, 14, 29, 33)
//   129a "Plot details" Fonts page: opens with the graph's fonts (not the application
//        defaults), a changed row is the only one applied, the plot frame stays, the Undo step
//        is named "Plot Properties" (no longer translated as a column-role change), Cancel
//        puts the fonts back
//   129b Axes dialog: a bigger axis-title / tick-number pt keeps the plot frame
//   129c line style names (PenWidget) are translated; the symbol list has one up triangle and
//        "+" is a cross; symbol edge width and error bar width show pt (values unchanged);
//        "Edge Color" reads 輪郭の色
//   129d the line colour takes the symbol edge / fill and the error bars along (and can be
//        switched off); the symbol edge colour takes the line along
//   129e edits show at once; Cancel (also after switching curves) and the close button put the
//        graph back as it was; Cancel after Apply keeps what was applied (129d)
//   129f the colour button opens from its colour sample too, with Origin's default colours and
//        the recent colours (kept in the settings); the dialog title is translated
//   129g error bars: PlotDialog::selectErrorBars() selects them and shows their page
//   129h settings: the default font buttons show the typeface and pt; Japanese typefaces
//        survive a restart
// =============================================================================
namespace {

int g129Failures = 0;

#define CHECK129(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g129Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard129
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    QString prevPreset;
    NonInteractiveGuard129()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed()),
          prevPreset(MultiLayer::newGraphStylePresetId())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard129()
    {
        MultiLayer::setNewGraphStylePresetId(prevPreset);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump129(int n = 6)
{
    for (int i = 0; i < n; ++i)
        QApplication::processEvents();
}

//! Runs the event loop for \a ms (the dialog applies an edit 200 ms after it is made).
void wait129(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents();
    }
}

QRect frame129(Graph *g)
{
    if (!g || !g->plotWidget())
        return QRect();
    Plot *p = g->plotWidget();
    p->updateLayout();
    return p->plotLayout()->canvasRect().translated(g->pos() + p->pos());
}

std::string rectStr129(const QRect &r)
{
    return "(" + std::to_string(r.x()) + "," + std::to_string(r.y()) + " "
            + std::to_string(r.width()) + "x" + std::to_string(r.height()) + ")";
}

bool sameFrame129(const QRect &a, const QRect &b)
{
    return std::abs(a.x() - b.x()) <= 1 && std::abs(a.y() - b.y()) <= 1
            && std::abs(a.width() - b.width()) <= 1 && std::abs(a.height() - b.height()) <= 1;
}

double pt129(const QFont &f)
{
    return f.pointSizeF() > 0 ? f.pointSizeF() : double(f.pointSize());
}

std::string str129(const QString &s)
{
    return s.toStdString();
}

template<typename T>
T *child129(QObject *root, const char *name)
{
    return root ? root->findChild<T *>(QString::fromLatin1(name)) : nullptr;
}

Table *makeTable129(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 10, 4);
    if (!t)
        return nullptr;
    for (int r = 0; r < 10; ++r) {
        t->setCell(r, 0, r * 1.0);
        t->setCell(r, 1, 2.0 + std::sin(r * 0.6) * 1.5);
        t->setCell(r, 2, 0.2 + 0.02 * r);
        t->setCell(r, 3, 1.0 + 0.3 * r);
    }
    return t;
}

QTabWidget *tabs129(PlotDialog *pd)
{
    QScrollArea *scroll = child129<QScrollArea>(pd, "PlotDialogContentScrollArea");
    return scroll ? qobject_cast<QTabWidget *>(scroll->widget()) : nullptr;
}

bool applyDialog129(PlotDialog *pd)
{
    bool ok = false;
    const bool invoked = QMetaObject::invokeMethod(pd, "acceptParams", Qt::DirectConnection,
                                                   Q_RETURN_ARG(bool, ok));
    pump129();
    return invoked && ok;
}

PlotDialog *openDialog129(ApplicationWindow *w, MultiLayer *ml)
{
    PlotDialog *pd = new PlotDialog(true, w);
    pd->setAttribute(Qt::WA_DeleteOnClose);
    pd->setMultiLayer(ml);
    pd->show();
    pump129();
    return pd;
}

//! Selects the curve \a index of the first layer in the dialog's tree.
bool selectCurveItem129(PlotDialog *pd, int index)
{
    QTreeWidget *tree = pd ? pd->findChild<QTreeWidget *>() : nullptr;
    QTreeWidgetItem *page = tree ? tree->topLevelItem(0) : nullptr;
    QTreeWidgetItem *layer = page && page->childCount() > 0 ? page->child(0) : nullptr;
    if (!layer || index >= layer->childCount())
        return false;
    layer->setExpanded(true);
    tree->setCurrentItem(layer->child(index));
    pump129();
    return tree->currentItem() == layer->child(index);
}

bool selectPageItem129(PlotDialog *pd)
{
    QTreeWidget *tree = pd ? pd->findChild<QTreeWidget *>() : nullptr;
    QTreeWidgetItem *page = tree ? tree->topLevelItem(0) : nullptr;
    if (!page)
        return false;
    tree->setCurrentItem(page);
    pump129();
    return tree->currentItem() == page;
}

PenWidget *penWidget129(PlotDialog *pd)
{
    return pd ? pd->findChild<PenWidget *>() : nullptr;
}

//! The symbol size box of the Symbol page (showing \a size).
QSpinBox *symbolSizeBox129(PlotDialog *pd, int size)
{
    QWidget *symPage = child129<QWidget>(pd, "PlotDialogSymbolPage");
    for (QSpinBox *sb : symPage ? symPage->findChildren<QSpinBox *>() : QList<QSpinBox *>()) {
        if (sb->maximum() >= 50 && sb->suffix().isEmpty() && sb->value() == size)
            return sb;
    }
    return nullptr;
}

void closeGraph129(MultiLayer *ml)
{
    if (!ml)
        return;
    ml->askOnCloseEvent(false);
    ml->close();
    pump129(3);
}

bool isJapaneseUi129()
{
    const QString t = QCoreApplication::translate("PlotDialog", "Plot details");
    for (const QChar c : t) {
        if (c.unicode() >= 0x3040)
            return true;
    }
    return false;
}

QwtErrorPlotCurve *errorBars129(Graph *gr)
{
    for (int i = 0; gr && i < gr->curves(); ++i) {
        if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(gr->plotItem(i)))
            return er;
    }
    return nullptr;
}

} // namespace

int runSuite129DialogsAndColors(ApplicationWindow *)
{
    g129Failures = 0;
    NonInteractiveGuard129 guard;

    ApplicationWindow *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmClosePlot2D = false;
    w->confirmCloseTable = false;
    MultiLayer::setNewGraphStylePresetId(QString());
    w->resize(1280, 860);
    w->show();
    pump129();

    Table *t = makeTable129(w, QStringLiteral("Dlg129"));
    CHECK129(t != nullptr, "129: table");
    if (!t) {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        return 1;
    }
    const bool ja = isJapaneseUi129();
    std::cout << "[INFO] 129: Japanese UI " << (ja ? "on" : "off") << "\n";

    // =========================================================================
    // 129a: the Fonts page of "Plot details"
    // =========================================================================
    {
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        pump129();
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK129(g != nullptr, "129a: graph");
        if (g) {
            // A graph whose fonts differ from the application defaults (14 / 12 / 10 pt).
            for (int a = 0; a < 4; ++a) {
                g->setAxisTitleFont(a,
                                    QFont(QStringLiteral("Arial"), a == QwtPlot::yLeft ? 17 : 15));
                g->setAxisFont(a, QFont(QStringLiteral("Arial"), 11));
            }
            if (Legend *leg = g->legend())
                leg->setFont(QFont(QStringLiteral("Arial"), 9));
            g->replot();
            pump129();
            const bool hasLegend = g->legend() != nullptr;
            const QRect frameBefore = frame129(g);
            QUndoStack *st = ml->undoStack();
            const int idx0 = st ? st->index() : -1;

            PlotDialog *pd = openDialog129(w, ml);
            CHECK129(selectPageItem129(pd), "129a: page item");
            QTabWidget *tabs = tabs129(pd);
            QWidget *fontsPage = child129<QWidget>(pd, "PlotDialogFontsPage");
            CHECK129(tabs && fontsPage && tabs->indexOf(fontsPage) >= 0,
                     "129a: the page item has no Fonts page");
            auto *tickPt = child129<QDoubleSpinBox>(pd, "PlotDialogFontTickNumbersPt");
            auto *titlePt = child129<QDoubleSpinBox>(pd, "PlotDialogFontAxisTitlesPt");
            auto *legPt = child129<QDoubleSpinBox>(pd, "PlotDialogFontLegendsPt");
            CHECK129(tickPt && titlePt && legPt, "129a: Fonts page pt boxes");
            if (tickPt && titlePt && legPt) {
                std::cout << "[INFO] 129a Fonts page opens with titles " << titlePt->value()
                          << " pt, numbers " << tickPt->value() << " pt, legend " << legPt->value()
                          << " pt\n";
                CHECK129(std::fabs(tickPt->value() - 11.0) < 0.01,
                         "129a: tick numbers pt shows " << tickPt->value()
                                                        << " (the graph has 11 pt)");
                CHECK129(std::fabs(titlePt->value() - 15.0) < 0.01,
                         "129a: axis titles pt shows " << titlePt->value()
                                                       << " (the graph has 15 pt)");
                if (hasLegend)
                    CHECK129(std::fabs(legPt->value() - 9.0) < 0.01,
                             "129a: legend pt shows " << legPt->value() << " (the graph has 9 pt)");
                CHECK129(tickPt->suffix() == QStringLiteral(" pt"), "129a: no pt unit on the box");

                // Change the tick numbers only; it shows at once (no Apply).
                tickPt->setValue(9.0);
                wait129(450);
                Graph *gn = ml->activeGraph();
                for (int a = 0; gn && a < 4; ++a) {
                    CHECK129(std::fabs(pt129(gn->axisFont(a)) - 9.0) < 0.01,
                             "129a: axis " << a << " tick numbers " << pt129(gn->axisFont(a))
                                           << " pt (want 9)");
                    const double want = a == QwtPlot::yLeft ? 17.0 : 15.0;
                    CHECK129(std::fabs(pt129(gn->axisTitleFont(a)) - want) < 0.01,
                             "129a: axis " << a << " title became " << pt129(gn->axisTitleFont(a))
                                           << " pt (a row not changed was applied; want " << want
                                           << ")");
                }
                if (gn && gn->legend())
                    CHECK129(std::fabs(pt129(gn->legend()->font()) - 9.0) < 0.01,
                             "129a: legend became " << pt129(gn->legend()->font()) << " pt");
                const QRect frameAfter = frame129(gn);
                std::cout << "[INFO] 129a frame " << rectStr129(frameBefore) << " -> "
                          << rectStr129(frameAfter) << "\n";
                CHECK129(sameFrame129(frameBefore, frameAfter),
                         "129a: the plot frame moved: " << rectStr129(frameBefore) << " -> "
                                                        << rectStr129(frameAfter));
                CHECK129(st && st->index() == idx0 + 1,
                         "129a: one Undo step expected, index " << (st ? st->index() : -1)
                                                                << " from " << idx0);
                if (st && st->index() > 0)
                    CHECK129(
                            st->text(st->index() - 1)
                                    == QCoreApplication::translate("PlotDialog", "Plot Properties"),
                            "129a: Undo step named " << str129(st->text(st->index() - 1)));
                CHECK129(ToriGraphFullJapaneseTranslator::lookupJapanese(
                                 QStringLiteral("Plot Properties"))
                                 == QString::fromUtf8("プロットの詳細の変更"),
                         "129a: \"Plot Properties\" is translated as "
                                 << str129(ToriGraphFullJapaneseTranslator::lookupJapanese(
                                            QStringLiteral("Plot Properties"))));
                // A bigger axis title pt keeps the frame too.
                titlePt->setValue(26.0);
                wait129(450);
                gn = ml->activeGraph();
                CHECK129(gn && std::fabs(pt129(gn->axisTitleFont(QwtPlot::xBottom)) - 26.0) < 0.01,
                         "129a: axis title pt not applied");
                CHECK129(sameFrame129(frameBefore, frame129(gn)),
                         "129a: the frame moved with the axis title pt: "
                                 << rectStr129(frameBefore) << " -> " << rectStr129(frame129(gn)));
            }
            // Cancel: back to the graph as it was.
            if (pd)
                pd->reject();
            pump129();
            Graph *gc = ml->activeGraph();
            CHECK129(gc && std::fabs(pt129(gc->axisFont(QwtPlot::xBottom)) - 11.0) < 0.01
                             && std::fabs(pt129(gc->axisTitleFont(QwtPlot::yLeft)) - 17.0) < 0.01,
                     "129a: Cancel did not restore the fonts");
            CHECK129(st && st->index() == idx0,
                     "129a: Cancel left the Undo index at " << (st ? st->index() : -1) << " (want "
                                                            << idx0 << ")");
        }
        closeGraph129(ml);
    }

    // =========================================================================
    // 129b: Axes dialog keeps the frame
    // =========================================================================
    {
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        pump129();
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK129(g != nullptr, "129b: graph");
        if (g) {
            const QRect before = frame129(g);
            {
                AxesDialog dlg;
                dlg.setGraph(g);
                auto *titlePt = child129<QDoubleSpinBox>(&dlg, "AxesDialogAxisTitlePt");
                auto *tickPt = child129<QDoubleSpinBox>(&dlg, "AxesDialogTickNumbersPt");
                CHECK129(titlePt && tickPt, "129b: Axes dialog pt boxes");
                if (titlePt && tickPt) {
                    titlePt->setValue(30.0);
                    tickPt->setValue(22.0);
                    bool ok = false;
                    QMetaObject::invokeMethod(&dlg, "updatePlot", Qt::DirectConnection,
                                              Q_RETURN_ARG(bool, ok));
                    CHECK129(ok, "129b: updatePlot failed");
                }
            }
            pump129();
            Graph *gn = ml->activeGraph();
            CHECK129(gn && std::fabs(pt129(gn->axisTitleFont(QwtPlot::xBottom)) - 30.0) < 0.01
                             && std::fabs(pt129(gn->axisFont(QwtPlot::xBottom)) - 22.0) < 0.01,
                     "129b: the Axes dialog did not apply the pt");
            const QRect after = frame129(gn);
            std::cout << "[INFO] 129b frame " << rectStr129(before) << " -> " << rectStr129(after)
                      << "\n";
            CHECK129(sameFrame129(before, after),
                     "129b: the plot frame moved: " << rectStr129(before) << " -> "
                                                    << rectStr129(after));
        }
        closeGraph129(ml);
    }

    // =========================================================================
    // 129c: names and units
    // =========================================================================
    {
        PenWidget pw(nullptr, QPen(Qt::black, 1.0));
        auto *styles = child129<QComboBox>(&pw, "PenWidgetLineStyle");
        CHECK129(styles && styles->count() == 6, "129c: PenWidget line style combo");
        const char *en[] = { "Solid", "Dash", "Dot", "DashDot", "DashDotDot" };
        const char *jaNames[] = { "実線", "破線", "点線", "一点鎖線", "二点鎖線" };
        for (int i = 0; styles && i < 5; ++i) {
            const QString shown = styles->itemText(i);
            CHECK129(!shown.startsWith(QLatin1Char(' ')),
                     "129c: line style shown with a leading space: '" << str129(shown) << "'");
            CHECK129(shown == QCoreApplication::translate("PenWidget", en[i]),
                     "129c: line style " << en[i] << " is not translated: " << str129(shown));
            CHECK129(ToriGraphFullJapaneseTranslator::lookupJapaneseInContext(
                             QStringLiteral("PenWidget"), QString::fromLatin1(en[i]))
                             == QString::fromUtf8(jaNames[i]),
                     "129c: dictionary has no " << jaNames[i] << " for " << en[i]);
            if (ja)
                CHECK129(shown == QString::fromUtf8(jaNames[i]),
                         "129c: line style shown as " << str129(shown));
        }

        SymbolBox sb;
        auto *lv = qobject_cast<QListView *>(sb.view());
        const int upRow = SymbolBox::symbolIndex(QwtSymbol::UTriangle);
        CHECK129(lv && lv->isRowHidden(upRow),
                 "129c: the second up triangle (UTriangle) is listed");
        sb.setStyle(QwtSymbol::UTriangle);
        CHECK129(sb.selectedSymbol() == QwtSymbol::UTriangle && lv && !lv->isRowHidden(upRow),
                 "129c: a curve with UTriangle is not shown");
        sb.setStyle(QwtSymbol::Ellipse);
        CHECK129(lv && lv->isRowHidden(upRow), "129c: UTriangle row stays listed");
        CHECK129(ToriGraphFullJapaneseTranslator::lookupJapaneseInContext(
                         QStringLiteral("SymbolBox"), QStringLiteral("Cross"))
                         .contains(QString::fromUtf8("十字")),
                 "129c: '+' symbol is not called a cross");
        if (ja)
            CHECK129(sb.itemText(SymbolBox::symbolIndex(QwtSymbol::Cross))
                             .contains(QString::fromUtf8("十字")),
                     "129c: '+' shown as "
                             << str129(sb.itemText(SymbolBox::symbolIndex(QwtSymbol::Cross))));
        CHECK129(ToriGraphFullJapaneseTranslator::lookupJapanese(QStringLiteral("Edge Color"))
                         == QString::fromUtf8("輪郭の色"),
                 "129c: Edge Color is " << str129(ToriGraphFullJapaneseTranslator::lookupJapanese(
                         QStringLiteral("Edge Color"))));
    }

    // Graph with two Line + Symbol curves, the first one with error bars (129c-129g).
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(3),
                                       Graph::LineSymbols);
    pump129();
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK129(g && g->curves() == 2, "129: two-curve graph");
    if (g) {
        CHECK129(g->addErrorBars(t->colName(1), t, t->colName(2), QwtErrorPlotCurve::Vertical),
                 "129: addErrorBars failed");
        pump129();
        if (QwtPlotCurve *c0 = g->curve(0)) {
            QwtSymbol s = c0->symbol();
            QPen sp = s.pen();
            sp.setWidthF(1.5);
            s.setPen(sp);
            s.setBrush(QBrush(sp.color()));
            c0->setSymbol(s);
        }
        g->replot();
    }

    // 129c (units): symbol edge width and error bar width in pt, value as stored
    if (g) {
        PlotDialog *pd = openDialog129(w, ml);
        CHECK129(selectCurveItem129(pd, 0), "129c: select curve");
        auto *edgeW = child129<QDoubleSpinBox>(pd, "PlotDialogSymbolEdgeWidth");
        CHECK129(edgeW && edgeW->suffix() == QStringLiteral(" pt"),
                 "129c: symbol edge width unit " << (edgeW ? str129(edgeW->suffix()) : "?"));
        CHECK129(edgeW && std::fabs(edgeW->value() - 1.5) < 0.01,
                 "129c: symbol edge width shows " << (edgeW ? edgeW->value() : -1) << " (pen 1.5)");
        QWidget *errPage = child129<QWidget>(pd, "PlotDialogErrorBarsPage");
        QDoubleSpinBox *errW = errPage ? errPage->findChild<QDoubleSpinBox *>() : nullptr;
        CHECK129(errW && errW->suffix() == QStringLiteral(" pt"),
                 "129c: error bar width unit " << (errW ? str129(errW->suffix()) : "?"));
        pd->reject();
        pump129();
        g = ml->activeGraph();
    }

    // =========================================================================
    // 129d: one series colour
    // =========================================================================
    if (g) {
        PlotDialog *pd = openDialog129(w, ml);
        CHECK129(selectCurveItem129(pd, 0), "129d: select curve");
        PenWidget *pw = penWidget129(pd);
        auto *edge = child129<ColorButton>(pd, "PlotDialogSymbolEdgeColor");
        auto *fill = child129<ColorButton>(pd, "PlotDialogSymbolFillColor");
        auto *link = child129<QCheckBox>(pd, "PlotDialogLinkSeriesColor");
        auto *linkSym = child129<QCheckBox>(pd, "PlotDialogLinkSeriesColorSymbol");
        CHECK129(pw && edge && fill && link && linkSym, "129d: dialog widgets");
        if (pw && edge && fill && link && linkSym) {
            CHECK129(link->isChecked() && linkSym->isChecked(),
                     "129d: the colours are not linked by default");
            const QColor red(200, 30, 30);
            pw->lineColorButton()->setColor(red);
            CHECK129(edge->color() == red, "129d: symbol edge did not follow the line colour");
            CHECK129(fill->color() == red, "129d: symbol fill did not follow the line colour");
            CHECK129(applyDialog129(pd), "129d: Apply failed");
            Graph *gn = ml->activeGraph();
            QwtPlotCurve *c0 = gn ? gn->curve(0) : nullptr;
            QwtErrorPlotCurve *er = errorBars129(gn);
            CHECK129(c0 && c0->pen().color().rgb() == red.rgb(), "129d: line colour not applied");
            CHECK129(c0 && c0->symbol().pen().color().rgb() == red.rgb(),
                     "129d: symbol edge colour not applied");
            CHECK129(c0 && c0->symbol().brush().color().rgb() == red.rgb(),
                     "129d: symbol fill colour not applied");
            CHECK129(er && er->color().rgb() == red.rgb(), "129d: error bars did not follow");

            // The edge colour takes the line along.
            const QColor green(20, 150, 40);
            edge->setColor(green);
            CHECK129(pw->lineColorButton()->color() == green,
                     "129d: the line did not follow the edge colour");
            CHECK129(applyDialog129(pd), "129d: Apply failed (2)");
            gn = ml->activeGraph();
            er = errorBars129(gn);
            CHECK129(gn && gn->curve(0)->pen().color().rgb() == green.rgb(),
                     "129d: line colour after the edge change");
            CHECK129(er && er->color().rgb() == green.rgb(),
                     "129d: error bars after the edge change");

            // Linking switched off: the line changes alone.
            link->setChecked(false);
            CHECK129(!linkSym->isChecked(), "129d: the two link boxes are not one setting");
            const QColor blue(30, 60, 220);
            pw->lineColorButton()->setColor(blue);
            CHECK129(edge->color() == green, "129d: the edge followed with linking off");
            CHECK129(applyDialog129(pd), "129d: Apply failed (3)");
            gn = ml->activeGraph();
            er = errorBars129(gn);
            CHECK129(gn && gn->curve(0)->pen().color().rgb() == blue.rgb()
                             && gn->curve(0)->symbol().pen().color().rgb() == green.rgb(),
                     "129d: linking off changed the symbol");
            CHECK129(er && er->color().rgb() == green.rgb(),
                     "129d: linking off changed the error bars");
            link->setChecked(true);
        }
        pd->reject(); // after Apply: keeps the applied colours
        pump129();
        g = ml->activeGraph();
        CHECK129(g && g->curve(0) && g->curve(0)->pen().color().rgb() == QColor(30, 60, 220).rgb(),
                 "129d: Cancel after Apply undid the applied colour");
    }

    // =========================================================================
    // 129e: edits show at once; Cancel restores (also across curves)
    // =========================================================================
    if (g) {
        QUndoStack *st = ml->undoStack();
        const int idx0 = st ? st->index() : -1;
        const int size0 = g->curve(0)->symbol().size().width();
        const int size1 = g->curve(1)->symbol().size().width();
        const QColor col1 = g->curve(1)->pen().color();
        PlotDialog *pd = openDialog129(w, ml);
        CHECK129(selectCurveItem129(pd, 0), "129e: select curve 0");
        QSpinBox *sizeBox = symbolSizeBox129(pd, size0);
        CHECK129(sizeBox != nullptr, "129e: symbol size box");
        if (sizeBox) {
            sizeBox->setValue(size0 + 7);
            wait129(450);
            Graph *gn = ml->activeGraph();
            CHECK129(gn && gn->curve(0)->symbol().size().width() == size0 + 7,
                     "129e: the symbol size was not shown at once (Apply needed): "
                             << (gn ? gn->curve(0)->symbol().size().width() : -1));
            // Another curve: its edits show too; the first curve's edit stays.
            CHECK129(selectCurveItem129(pd, 1), "129e: select curve 1");
            if (PenWidget *pw = penWidget129(pd)) {
                pw->lineColorButton()->setColor(QColor(250, 120, 0));
                wait129(450);
            }
            gn = ml->activeGraph();
            CHECK129(gn && gn->curve(1)->pen().color().rgb() == QColor(250, 120, 0).rgb(),
                     "129e: curve 1 colour not shown at once");
            CHECK129(gn && gn->curve(0)->symbol().size().width() == size0 + 7,
                     "129e: switching curves lost the first edit");
        }
        pd->reject();
        pump129();
        Graph *gc = ml->activeGraph();
        CHECK129(gc && gc->curve(0)->symbol().size().width() == size0
                         && gc->curve(1)->symbol().size().width() == size1,
                 "129e: Cancel did not restore the symbol sizes: "
                         << (gc ? gc->curve(0)->symbol().size().width() : -1) << " (want " << size0
                         << ")");
        CHECK129(gc && gc->curve(1)->pen().color().rgb() == col1.rgb(),
                 "129e: Cancel did not restore curve 1's colour");
        CHECK129(st && st->index() == idx0,
                 "129e: Cancel left Undo index " << (st ? st->index() : -1) << " (want " << idx0
                                                 << ")");

        // The close button is Cancel too.
        pd = openDialog129(w, ml);
        selectCurveItem129(pd, 0);
        if (QSpinBox *sb = symbolSizeBox129(pd, size0)) {
            sb->setValue(size0 + 3);
            wait129(450);
        }
        pd->close();
        pump129();
        gc = ml->activeGraph();
        CHECK129(gc && gc->curve(0)->symbol().size().width() == size0,
                 "129e: closing the window kept the edit");
        g = gc;
    }

    // =========================================================================
    // 129f: colour button and recent colours
    // =========================================================================
    {
        const QString ini = QDir::temp().filePath(QStringLiteral("torigraph_suite129_colors_%1.ini")
                                                          .arg(QCoreApplication::applicationPid()));
        QFile::remove(ini);
        const QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
        qputenv("TORIGRAPH_SETTINGS_INI", ini.toLocal8Bit());

        ColorHistory::clear();
        CHECK129(ColorHistory::recent().isEmpty(), "129f: clear");
        ColorHistory::add(QColor(0x12, 0x34, 0x56));
        ColorHistory::add(QColor(Qt::red));
        ColorHistory::add(QColor(0x12, 0x34, 0x56)); // moves up, not twice
        QList<QColor> rec = ColorHistory::recent();
        CHECK129(rec.size() == 2 && rec.at(0) == QColor(0x12, 0x34, 0x56)
                         && rec.at(1) == QColor(Qt::red),
                 "129f: recent colours order " << rec.size());
        for (int i = 0; i < 15; ++i)
            ColorHistory::add(QColor(i * 10, 0, 0));
        CHECK129(ColorHistory::recent().size() == ColorHistory::kMaxColors,
                 "129f: recent colours not limited");
        CHECK129(ApplicationWindow::getSettings()
                                 .value(QStringLiteral("/General/RecentColors"))
                                 .toStringList()
                                 .size()
                         == ColorHistory::kMaxColors,
                 "129f: recent colours not kept in the settings");
        const QList<QColor> origin = ColorHistory::originDefaultColors();
        CHECK129(origin.size() == 24 && origin.at(1) == QColor(Qt::red)
                         && origin.at(3) == QColor(Qt::blue),
                 "129f: Origin default colours");
        ColorHistory::clear();
        ColorHistory::add(QColor(0x12, 0x34, 0x56));

        ColorButton *cb = new ColorButton(w);
        cb->setColor(Qt::white);
        cb->show();
        pump129();
        QFrame *display = child129<QFrame>(cb, "ColorButtonDisplay");
        CHECK129(display != nullptr, "129f: colour sample");

        int originCount = -1, recentCount = -1;
        bool sawPopup = false;
        QString moreText;
        qApp->setProperty("torigraph_noninteractive", QVariant());
        QTimer::singleShot(200, [&]() {
            QWidget *pop = QApplication::activePopupWidget();
            if (!pop || pop->objectName() != QLatin1String("ColorPickerPopup"))
                return;
            sawPopup = true;
            const QList<QToolButton *> originBtns =
                    pop->findChildren<QToolButton *>(QStringLiteral("ColorPickerOriginSwatch"));
            const QList<QToolButton *> recentBtns =
                    pop->findChildren<QToolButton *>(QStringLiteral("ColorPickerRecentSwatch"));
            originCount = originBtns.size();
            recentCount = recentBtns.size();
            if (auto *more = pop->findChild<QPushButton *>(QStringLiteral("ColorPickerMoreColors")))
                moreText = more->text();
            if (originBtns.size() > 3)
                originBtns.at(3)->click(); // Blue
            else
                pop->close();
        });
        // Safety net: never leave a popup open.
        QTimer::singleShot(4000, []() {
            if (QWidget *pop = QApplication::activePopupWidget())
                pop->close();
        });
        if (display) {
            QMouseEvent press(QEvent::MouseButtonPress, QPointF(5, 5), Qt::LeftButton,
                              Qt::LeftButton, Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease, QPointF(5, 5), Qt::LeftButton,
                                Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(display, &press);
            QApplication::sendEvent(display, &release);
        }
        qApp->setProperty("torigraph_noninteractive", true);
        pump129();
        CHECK129(sawPopup, "129f: clicking the colour sample did not open the chooser");
        CHECK129(originCount == 24, "129f: Origin default colours shown: " << originCount);
        CHECK129(recentCount == 1, "129f: recent colours shown: " << recentCount);
        CHECK129(cb->color() == QColor(Qt::blue),
                 "129f: the colour picked was not set: " << str129(cb->color().name()));
        rec = ColorHistory::recent();
        CHECK129(rec.size() == 2 && rec.at(0) == QColor(Qt::blue),
                 "129f: the colour picked is not first in the recent colours");
        if (ja)
            CHECK129(moreText == QString::fromUtf8("その他の色..."),
                     "129f: More Colors shown as " << str129(moreText));
        CHECK129(ToriGraphFullJapaneseTranslator::lookupJapanese(QStringLiteral("Select Color"))
                         == QString::fromUtf8("色の選択"),
                 "129f: colour dialog title not translated");
        delete cb;
        ColorHistory::clear();
        qputenv("TORIGRAPH_SETTINGS_INI", prevIni);
        QFile::remove(ini);
    }

    // =========================================================================
    // 129g: error bars page
    // =========================================================================
    if (g) {
        PlotDialog *pd = openDialog129(w, ml);
        const bool ok = pd->selectErrorBars(0); // the data curve: its error bars
        QTreeWidget *tree = pd->findChild<QTreeWidget *>();
        QTreeWidgetItem *cur = tree ? tree->currentItem() : nullptr;
        auto *ci = dynamic_cast<CurveTreeItem *>(cur);
        QTabWidget *tabs = tabs129(pd);
        QWidget *errPage = child129<QWidget>(pd, "PlotDialogErrorBarsPage");
        CHECK129(ok, "129g: selectErrorBars(data curve) failed");
        CHECK129(ci && dynamic_cast<const QwtErrorPlotCurve *>(ci->plotItem()),
                 "129g: the error bars are not selected");
        CHECK129(tabs && errPage && tabs->currentWidget() == errPage,
                 "129g: the Error Bars page is not shown");
        Graph *gn = ml->activeGraph();
        int errIdx = -1;
        for (int i = 0; gn && i < gn->curves(); ++i) {
            if (dynamic_cast<QwtErrorPlotCurve *>(gn->plotItem(i)))
                errIdx = i;
        }
        CHECK129(errIdx >= 0 && pd->selectErrorBars(errIdx), "129g: selectErrorBars(error bars)");
        CHECK129(!pd->selectErrorBars(1), "129g: a curve without error bars was accepted");
        pd->reject();
        pump129();
    }
    closeGraph129(ml);

    // =========================================================================
    // 129h: default fonts in the settings
    // =========================================================================
    {
        ConfigDialog *cfg = new ConfigDialog(w);
        auto *btn = child129<QPushButton>(cfg, "ConfigDefaultAxisTitleFont");
        CHECK129(btn != nullptr, "129h: default font button");
        if (btn) {
            std::cout << "[INFO] 129h button: " << str129(btn->text()) << "\n";
            CHECK129(btn->text().contains(w->plotAxesFont.family())
                             && btn->text().contains(QStringLiteral(" pt")),
                     "129h: the button does not show the font: " << str129(btn->text()));
        }
        delete cfg;

        const QString ini = QDir::temp().filePath(QStringLiteral("torigraph_suite129_fonts_%1.ini")
                                                          .arg(QCoreApplication::applicationPid()));
        QFile::remove(ini);
        const QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
        qputenv("TORIGRAPH_SETTINGS_INI", ini.toLocal8Bit());
        {
            ApplicationWindow *w1 = new ApplicationWindow();
            w1->plotAxesFont = QFont(QStringLiteral("Yu Gothic"), 13);
            w1->plotTitleFont = QFont(QStringLiteral("Meiryo"), 15);
            w1->plotLegendFont = QFont(QStringLiteral("MS PGothic"), 10);
            w1->saveSettings();
            ApplicationWindow::getSettings().sync();
            w1->savedProject();
            w1->setOleEmbeddedMode(true);
            delete w1;
            pump129();
            ApplicationWindow *w2 = new ApplicationWindow();
            std::cout << "[INFO] 129h after restart: " << str129(w2->plotAxesFont.family()) << " / "
                      << str129(w2->plotTitleFont.family()) << " / "
                      << str129(w2->plotLegendFont.family()) << "\n";
            CHECK129(w2->plotAxesFont.family() == QStringLiteral("Yu Gothic"),
                     "129h: Yu Gothic became " << str129(w2->plotAxesFont.family()));
            CHECK129(w2->plotTitleFont.family() == QStringLiteral("Meiryo"),
                     "129h: Meiryo became " << str129(w2->plotTitleFont.family()));
            CHECK129(w2->plotLegendFont.family() == QStringLiteral("MS PGothic"),
                     "129h: MS PGothic became " << str129(w2->plotLegendFont.family()));
            w2->savedProject();
            w2->setOleEmbeddedMode(true);
            delete w2;
            pump129();
        }
        qputenv("TORIGRAPH_SETTINGS_INI", prevIni);
        QFile::remove(ini);
    }

    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    pump129();

    if (g129Failures == 0)
        std::cout << "[PASS] Suite 129 dialogs and colors passed\n";
    return g129Failures == 0 ? 0 : 1;
}
