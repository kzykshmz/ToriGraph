/***************************************************************************
    File                 : ole_test_suites_171.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 171: Japanese UI default face (U1-01),
                           Alt+key clash in the window context menu (U1-02), Qt's own
                           strings in Japanese (U1-03) and graph.export_ole leaving the
                           user's graph fonts and the saved state alone (U1-04).
 ***************************************************************************/

// 171a Japanese UI: the automatic UI / worksheet font is Arial with BIZ UDPGothic as the
//      fallback for kana and kanji (v9 settings with Arial and unset fonts), so Japanese text
//      is measured with BIZ UDPGothic advances and Latin text with Arial ones (skipped with a
//      note when BIZ UDPGothic is not installed); the worksheet header and dialog contents
//      follow. The application default font stays without the fallback, so an Arial graph
//      text is painted as before (on screen and on an export device).
// 171b a face the user picked (Meiryo UI, Yu Gothic UI saved at v9) is not changed.
// 171c English UI: no fallback; switching to Japanese adds it (also to an open worksheet),
//      switching back removes it.
// 171d Qt's own strings are translated in the Japanese UI ("Close Tab" on the MDI tabs).
// 171e the window context menu (Project Explorer) has no duplicate Alt+key in either
//      language and UI style (Note: "Save Note As" vs "Resize Window").
// 171f graph.export_ole keeps the fonts of the exported graph and of the other graphs, and a
//      saved project stays saved; with a style preset the project is modified.

#include "ole_test_common.h"

#include "Matrix.h"
#include "ModernUiTheme.h"
#include "MultiLayer.h"
#include "Note.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFontMetricsF>
#include <QDialog>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QMdiArea>
#include <QMenu>
#include <QSettings>
#include <QTabBar>
#include <QTableView>
#include <QTemporaryDir>
#include <iostream>

namespace {

int g171Failures = 0;

#define CHECK171(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 171" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g171Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump171(int ms = 60)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct NonInteractiveGuard171
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard171()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard171()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

// Puts the settings keys this suite touches back as they were.
struct SettingsGuard171
{
    QMap<QString, QVariant> prev;
    explicit SettingsGuard171(const QStringList &keys)
    {
        QSettings &st = ApplicationWindow::getSettings();
        for (const QString &k : keys)
            prev.insert(k, st.contains(k) ? st.value(k) : QVariant());
    }
    ~SettingsGuard171()
    {
        QSettings &st = ApplicationWindow::getSettings();
        for (auto it = prev.cbegin(); it != prev.cend(); ++it) {
            if (it.value().isValid())
                st.setValue(it.key(), it.value());
            else
                st.remove(it.key());
        }
        st.sync();
    }
};

ApplicationWindow *newWindow171()
{
    auto *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmCloseTable = false;
    w->confirmCloseMatrix = false;
    w->confirmClosePlot2D = false;
    w->confirmClosePlot3D = false;
    w->confirmCloseFolder = false;
    w->confirmCloseNotes = false;
    return w;
}

void deleteWindow171(ApplicationWindow *w)
{
    if (!w)
        return;
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

QStringList fontEntry171(const QString &family, const QString &pt)
{
    return QStringList{ family, pt, QStringLiteral("50"), QStringLiteral("0") };
}

QString famStr171(const QFont &f)
{
    return f.family() + QStringLiteral(" [") + f.families().join(QStringLiteral(", "))
            + QStringLiteral("]");
}

QFont withFamilies171(QFont f, const QStringList &families)
{
    f.setFamily(families.value(0));
    f.setFamilies(families.size() > 1 ? families : QStringList());
    return f;
}

QTableView *tableView171(Table *t)
{
    return t ? t->findChild<QTableView *>() : nullptr;
}

// Lower-cased Alt+key of a menu text ("&&" is a literal ampersand), or QChar() if none.
QChar mnemonic171(const QString &text)
{
    for (int i = 0; i + 1 < text.size(); ++i) {
        if (text.at(i) != QLatin1Char('&'))
            continue;
        if (text.at(i + 1) == QLatin1Char('&')) {
            ++i;
            continue;
        }
        return text.at(i + 1).toLower();
    }
    return QChar();
}

// Reports the Alt+keys used twice among the visible top-level entries of `menu`.
QString duplicateMnemonics171(QMenu *menu)
{
    QMap<QChar, QStringList> byKey;
    for (QAction *a : menu->actions()) {
        if (!a || a->isSeparator() || !a->isVisible())
            continue;
        const QString text = a->menu() ? a->menu()->title() : a->text();
        const QChar k = mnemonic171(text);
        if (!k.isNull())
            byKey[k] << text;
    }
    QStringList out;
    for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
        if (it.value().size() > 1)
            out << QString(it.key()) + QStringLiteral(": ") + it.value().join(QStringLiteral(" | "));
    }
    return out.join(QStringLiteral("; "));
}

struct Rpc171
{
    PythonAutomationServer *srv = nullptr;
    int id = 17100;
    QJsonObject call(const QString &method, const QJsonObject &params)
    {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++id;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        const QJsonObject resp = srv->handleRpcRequest(req);
        QCoreApplication::processEvents();
        if (resp.contains(QStringLiteral("error")))
            std::cerr << "[INFO] 171: " << method.toStdString() << " error: "
                      << QJsonDocument(resp.value(QStringLiteral("error")).toObject())
                                 .toJson(QJsonDocument::Compact)
                                 .toStdString()
                      << "\n";
        return resp;
    }
    static bool ok(const QJsonObject &resp) { return !resp.contains(QStringLiteral("error")); }
};

Graph *firstLayer171(ApplicationWindow *w, const QString &name)
{
    for (MyWidget *mw : w->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw)->activeGraph();
    }
    return nullptr;
}

struct GraphFonts171
{
    QString axisTitle[QwtPlot::axisCnt];
    QString axisScale[QwtPlot::axisCnt];
    QString legend;
    QString title;
};

GraphFonts171 fontsOf171(Graph *g)
{
    GraphFonts171 f;
    if (!g)
        return f;
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
        f.axisTitle[ax] = g->axisTitleFont(ax).family();
        f.axisScale[ax] = g->axisFont(ax).family();
    }
    if (Legend *leg = g->legend())
        f.legend = leg->font().family();
    if (g->plotWidget())
        f.title = g->plotWidget()->title().font().family();
    return f;
}

QString diffFonts171(const GraphFonts171 &a, const GraphFonts171 &b)
{
    QStringList out;
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
        if (a.axisTitle[ax] != b.axisTitle[ax])
            out << QStringLiteral("axis %1 title %2 -> %3").arg(ax).arg(a.axisTitle[ax], b.axisTitle[ax]);
        if (a.axisScale[ax] != b.axisScale[ax])
            out << QStringLiteral("axis %1 labels %2 -> %3").arg(ax).arg(a.axisScale[ax], b.axisScale[ax]);
    }
    if (a.legend != b.legend)
        out << QStringLiteral("legend %1 -> %2").arg(a.legend, b.legend);
    if (a.title != b.title)
        out << QStringLiteral("title %1 -> %2").arg(a.title, b.title);
    return out.join(QStringLiteral("; "));
}

} // namespace

int runSuite171JapaneseUiFontMenusAndOleFonts(ApplicationWindow * /*mw*/)
{
    g171Failures = 0;
    std::cout << "[INFO] Running Suite 171: Japanese UI face, window menu Alt+keys, Qt strings, "
                 "export_ole fonts...\n";
    NonInteractiveGuard171 guard;
    SettingsGuard171 settingsGuard(QStringList{
            QStringLiteral("/General/Language"), QStringLiteral("/General/Font"),
            QStringLiteral("/Tables/Fonts"), QStringLiteral("/2DPlots/ToriGraphStyleVersion"),
            QStringLiteral("/General/UiStyle") });
    QSettings &st = ApplicationWindow::getSettings();
    const QString biz = ModernUiTheme::japaneseUiFamily();
    const QString jaText = QStringLiteral("ロングネーム");
    const QString latinText = QStringLiteral("Long Name 123");
    if (biz.isEmpty())
        std::cout << "[INFO] 171: BIZ UDPGothic is not installed; the fallback checks only "
                     "verify that nothing is added\n";

    // ---- 171a: Japanese UI, v9 Arial (and unset) fonts --------------------------------------
    for (int variant = 0; variant < 2; ++variant) {
        const char *tag = variant == 0 ? "171a(v9 Arial)" : "171a(unset)";
        st.setValue("/General/Language", QStringLiteral("ja"));
        st.setValue("/2DPlots/ToriGraphStyleVersion", 9);
        if (variant == 0) {
            st.setValue("/General/Font", fontEntry171(QStringLiteral("Arial"), QStringLiteral("10.5")));
            st.setValue("/Tables/Fonts",
                        fontEntry171(QStringLiteral("Arial"), QStringLiteral("12"))
                                + fontEntry171(QStringLiteral("Arial"), QStringLiteral("12")));
        } else {
            st.remove("/General/Font");
            st.remove("/Tables/Fonts");
        }
        st.sync();
        ApplicationWindow *w = newWindow171();
        pump171();
        const QStringList wanted = biz.isEmpty() ? QStringList() : QStringList{ QStringLiteral("Arial"), biz };
        CHECK171(w->appFont.family() == QLatin1String("Arial") && w->appFont.families() == wanted,
                 tag << ": UI font " << famStr171(w->appFont).toStdString());
        CHECK171(w->tableTextFont.family() == QLatin1String("Arial")
                         && w->tableTextFont.families() == wanted
                         && w->tableHeaderFont.family() == QLatin1String("Arial")
                         && w->tableHeaderFont.families() == wanted,
                 tag << ": worksheet fonts " << famStr171(w->tableTextFont).toStdString() << " / "
                     << famStr171(w->tableHeaderFont).toStdString());
        CHECK171(!ModernUiTheme::hasJapaneseUiFontFallback(qApp->font()),
                 tag << ": application default font carries the UI fallback: "
                     << famStr171(qApp->font()).toStdString());
        CHECK171(ModernUiTheme::hasJapaneseUiFontFallback(QApplication::font("QDialog"))
                         == !biz.isEmpty(),
                 tag << ": dialog font " << famStr171(QApplication::font("QDialog")).toStdString());
        {
            QDialog dlg(w);
            auto *lb = new QLabel(jaText, &dlg);
            dlg.ensurePolished();
            lb->ensurePolished();
            CHECK171(ModernUiTheme::hasJapaneseUiFontFallback(lb->font()) == !biz.isEmpty(),
                     tag << ": dialog label font " << famStr171(lb->font()).toStdString());
            // Graph text: an Arial font painted on an export device is not given the fallback.
            QImage img(40, 40, QImage::Format_ARGB32);
            QPainter p(&img);
            p.setFont(QFont(QStringLiteral("Arial"), 22));
            CHECK171(!ModernUiTheme::hasJapaneseUiFontFallback(p.font()),
                     tag << ": export painter font " << famStr171(p.font()).toStdString());
            p.end();
        }

        Table *t = w->newTable();
        pump171();
        QTableView *tv = tableView171(t);
        CHECK171(tv != nullptr, tag << ": worksheet view not found");
        if (tv) {
            // A widget font resolved against its parent lists its own family first, so compare
            // the fallback rather than the whole list.
            const QFont hf = tv->horizontalHeader()->font();
            const bool wantFallback = !biz.isEmpty();
            CHECK171(hf.family() == QLatin1String("Arial")
                             && ModernUiTheme::hasJapaneseUiFontFallback(hf) == wantFallback,
                     tag << ": worksheet header font " << famStr171(hf).toStdString());
            CHECK171(ModernUiTheme::hasJapaneseUiFontFallback(tv->font()) == wantFallback,
                     tag << ": worksheet cell font " << famStr171(tv->font()).toStdString());
            if (!biz.isEmpty() && variant == 0) {
                const QFont bizRef = withFamilies171(hf, QStringList{ biz });
                const QFont arialOnly = withFamilies171(hf, QStringList{ QStringLiteral("Arial") });
                const qreal wNow = QFontMetricsF(hf).horizontalAdvance(jaText);
                const qreal wBiz = QFontMetricsF(bizRef).horizontalAdvance(jaText);
                const qreal wOld = QFontMetricsF(arialOnly).horizontalAdvance(jaText);
                const qreal lNow = QFontMetricsF(hf).horizontalAdvance(latinText);
                const qreal lArial = QFontMetricsF(arialOnly).horizontalAdvance(latinText);
                std::cout << "[INFO] 171a: header " << hf.pointSizeF() << " pt, '"
                          << jaText.toStdString() << "' width " << wNow << " px (BIZ UDPGothic "
                          << wBiz << ", Arial alone / Windows fallback " << wOld << "); '"
                          << latinText.toStdString() << "' " << lNow << " px (Arial " << lArial
                          << ")\n";
                CHECK171(qAbs(wNow - wBiz) < 0.5,
                         "171a: Japanese text not measured with BIZ UDPGothic: " << wNow
                                 << " vs " << wBiz);
                CHECK171(qAbs(lNow - lArial) < 0.5,
                         "171a: Latin text not measured with Arial: " << lNow << " vs " << lArial);
            }
        }
        deleteWindow171(w);
    }

    // ---- 171b: a face the user picked stays ----------------------------------------------------
    {
        st.setValue("/General/Language", QStringLiteral("ja"));
        st.setValue("/2DPlots/ToriGraphStyleVersion", 9);
        st.setValue("/General/Font", fontEntry171(QStringLiteral("Meiryo UI"), QStringLiteral("11")));
        st.setValue("/Tables/Fonts",
                    fontEntry171(QStringLiteral("Yu Gothic UI"), QStringLiteral("12"))
                            + fontEntry171(QStringLiteral("Yu Gothic UI"), QStringLiteral("12")));
        st.sync();
        ApplicationWindow *w = newWindow171();
        pump171();
        CHECK171(w->appFont.family() == QLatin1String("Meiryo UI")
                         && !ModernUiTheme::hasJapaneseUiFontFallback(w->appFont),
                 "171b: user UI font changed: " << famStr171(w->appFont).toStdString());
        CHECK171(w->tableTextFont.family() == QLatin1String("Yu Gothic UI")
                         && w->tableHeaderFont.family() == QLatin1String("Yu Gothic UI")
                         && !ModernUiTheme::hasJapaneseUiFontFallback(w->tableTextFont),
                 "171b: user worksheet font changed: " << famStr171(w->tableTextFont).toStdString());
        deleteWindow171(w);
    }

    // ---- 171c: English UI, switching languages -------------------------------------------------
    {
        st.setValue("/General/Language", QStringLiteral("en"));
        st.setValue("/2DPlots/ToriGraphStyleVersion", 10);
        st.setValue("/General/Font", fontEntry171(QStringLiteral("Arial"), QStringLiteral("10.5")));
        st.setValue("/Tables/Fonts",
                    fontEntry171(QStringLiteral("Arial"), QStringLiteral("12"))
                            + fontEntry171(QStringLiteral("Arial"), QStringLiteral("12")));
        st.sync();
        ApplicationWindow *w = newWindow171();
        pump171();
        CHECK171(w->appFont.family() == QLatin1String("Arial") && w->appFont.families().isEmpty(),
                 "171c: English UI font " << famStr171(w->appFont).toStdString());
        Table *t = w->newTable();
        pump171();
        w->switchToLanguage(QStringLiteral("ja"));
        pump171();
        QTableView *tv = tableView171(t);
        if (!biz.isEmpty()) {
            CHECK171(ModernUiTheme::hasJapaneseUiFontFallback(w->appFont)
                             && ModernUiTheme::hasJapaneseUiFontFallback(
                                     QApplication::font("QDialog"))
                             && !ModernUiTheme::hasJapaneseUiFontFallback(qApp->font()),
                     "171c: switching to Japanese did not add the fallback: "
                             << famStr171(w->appFont).toStdString());
            CHECK171(tv && ModernUiTheme::hasJapaneseUiFontFallback(tv->horizontalHeader()->font()),
                     "171c: open worksheet header without the fallback after switching");
        }
        w->switchToLanguage(QStringLiteral("en"));
        pump171();
        CHECK171(!ModernUiTheme::hasJapaneseUiFontFallback(w->appFont)
                         && !ModernUiTheme::hasJapaneseUiFontFallback(qApp->font())
                         && !ModernUiTheme::hasJapaneseUiFontFallback(QApplication::font("QDialog"))
                         && (!tv || !ModernUiTheme::hasJapaneseUiFontFallback(
                                            tv->horizontalHeader()->font())),
                 "171c: switching back to English kept the fallback");
        deleteWindow171(w);
    }

    // ---- 171d / 171e: Japanese Qt strings and window context menu Alt+keys --------------------
    for (const char *lang : { "ja", "en" }) {
        st.setValue("/General/Language", QString::fromLatin1(lang));
        st.sync();
        ApplicationWindow *w = newWindow171();
        pump171();
        const bool ja = qstrcmp(lang, "ja") == 0;
        if (ja) {
            const QString closeTab = QCoreApplication::translate("CloseButton", "Close Tab");
            CHECK171(closeTab != QLatin1String("Close Tab"),
                     "171d: Qt strings not translated (CloseButton/Close Tab)");
        }
        for (int style = 0; style < 2; ++style) {
            w->setUiStyle(style == 0 ? ApplicationWindow::UiStyle::ToriGraph
                                     : ApplicationWindow::UiStyle::OriginPro,
                          false);
            pump171(40);
            const std::string tag = std::string("171e(") + lang + (style == 0 ? ",ToriGraph)" : ",GUI1.0)");
            Note *note = w->newNote();
            Table *table = w->newTable();
            Matrix *matrix = w->newMatrix();
            pump171(40);
            for (MyWidget *win : { static_cast<MyWidget *>(note), static_cast<MyWidget *>(table),
                                   static_cast<MyWidget *>(matrix) }) {
                if (!win)
                    continue;
                if (QMenu *m = w->showWindowMenuImpl(win)) {
                    const QString dups = duplicateMnemonics171(m);
                    CHECK171(dups.isEmpty(), tag << " " << win->metaObject()->className()
                                                 << ": duplicate Alt+keys: " << dups.toStdString());
                    delete m;
                }
            }
            if (ja && style == 0 && w->isTabbedWorkspaceView()) {
                // The MDI tabs' close buttons carry Qt's tooltip.
                for (QTabBar *bar : w->d_workspace.findChildren<QTabBar *>()) {
                    for (int i = 0; i < bar->count(); ++i) {
                        QWidget *btn = bar->tabButton(i, QTabBar::RightSide);
                        if (!btn)
                            btn = bar->tabButton(i, QTabBar::LeftSide);
                        if (btn && !btn->toolTip().isEmpty())
                            CHECK171(btn->toolTip() != QLatin1String("Close Tab"),
                                     "171d: MDI tab close tooltip still English");
                    }
                }
            }
            if (QAction *resize = w->findChild<QAction *>(QStringLiteral("actionResizeWindow"))) {
                QAction *saveNote = w->findChild<QAction *>(QStringLiteral("actionSaveNote"));
                QAction *maximize = w->findChild<QAction *>(QStringLiteral("actionMaximizeWindow"));
                const QChar k = mnemonic171(resize->text());
                CHECK171(!k.isNull() && (!saveNote || mnemonic171(saveNote->text()) != k)
                                 && (!maximize || mnemonic171(maximize->text()) != k),
                         tag << ": Resize Window Alt+key '" << resize->text().toStdString()
                             << "' clashes");
            }
            for (MyWidget *win : { static_cast<MyWidget *>(note), static_cast<MyWidget *>(table),
                                   static_cast<MyWidget *>(matrix) }) {
                if (win) {
                    win->askOnCloseEvent(false);
                    win->close();
                }
            }
            pump171(40);
        }
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        deleteWindow171(w);
    }

    // ---- 171f: graph.export_ole leaves the user's graphs and the saved state alone ------------
    {
        st.setValue("/General/Language", QStringLiteral("ja"));
        st.sync();
        ApplicationWindow *w = newWindow171();
        w->setHeadlessMode(true);
        pump171();
        Rpc171 rpc;
        rpc.srv = w->pythonAutomationServer();
        CHECK171(rpc.srv != nullptr, "171f: pythonAutomationServer null");
        QTemporaryDir tmp;
        if (rpc.srv && tmp.isValid()) {
            CHECK171(Rpc171::ok(rpc.call(QStringLiteral("table.create"),
                                         QJsonObject{ { "rows", 4 },
                                                      { "cols", 2 },
                                                      { "name", "T171" },
                                                      { "col_names", QJsonArray{ "X", "Y" } } })),
                     "171f: table.create");
            CHECK171(Rpc171::ok(rpc.call(
                             QStringLiteral("table.set_data_dict"),
                             QJsonObject{ { "table", "T171" },
                                          { "data", QJsonObject{ { "X", QJsonArray{ 1, 2, 3, 4 } },
                                                                 { "Y", QJsonArray{ 2, 4, 3, 5 } } } },
                                          { "column_order", QJsonArray{ "X", "Y" } } })),
                     "171f: table.set_data_dict");
            for (const char *gname : { "G171A", "G171B" }) {
                CHECK171(Rpc171::ok(rpc.call(QStringLiteral("plot.xy"),
                                             QJsonObject{ { "table", "T171" },
                                                          { "x_col", "X" },
                                                          { "y_cols", QJsonArray{ "Y" } },
                                                          { "graph_name", gname } })),
                         "171f: plot.xy " << gname);
            }
            Graph *gA = firstLayer171(w, QStringLiteral("G171A"));
            Graph *gB = firstLayer171(w, QStringLiteral("G171B"));
            CHECK171(gA && gB, "171f: graphs not found");
            if (gA && gA->plotWidget()) {
                // On screen, too, graph text is not given the UI fallback (Japanese UI here).
                QwtScaleWidget *sw = gA->plotWidget()->axisWidget(QwtPlot::xBottom);
                CHECK171(sw && !ModernUiTheme::hasJapaneseUiFontFallback(sw->font())
                                 && !ModernUiTheme::hasJapaneseUiFontFallback(gA->plotWidget()->font()),
                         "171f: graph axis widget font carries the UI fallback: "
                                 << (sw ? famStr171(sw->font()).toStdString() : std::string("-")));
            }
            if (gA && gB) {
                gA->setAxisTitleFont(QwtPlot::xBottom, QFont(QStringLiteral("BIZ UDPGothic"), 20));
                gA->setAxisTitleFont(QwtPlot::yLeft, QFont(QStringLiteral("Yu Mincho"), 20));
                gA->setAxisFont(QwtPlot::yLeft, QFont(QStringLiteral("Times New Roman"), 18));
                if (Legend *leg = gA->legend())
                    leg->setFont(QFont(QStringLiteral("Meiryo"), 16));
                gB->setAxisTitleFont(QwtPlot::yLeft, QFont(QStringLiteral("MS Gothic"), 22));
                gB->setAxisFont(QwtPlot::xBottom, QFont(QStringLiteral("Georgia"), 18));
                pump171();
                // A font change on a graph marks the project modified (else the saved-state
                // checks below would prove nothing).
                CHECK171(!w->saved, "171f: changing graph fonts did not mark the project modified");
                w->savedProject();
                pump171();
                const GraphFonts171 beforeA = fontsOf171(gA);
                const GraphFonts171 beforeB = fontsOf171(gB);
                const QRect frameA = MultiLayer::layerFrameRect(gA), placeA = gA->geometry();
                const QRect frameB = MultiLayer::layerFrameRect(gB), placeB = gB->geometry();
                CHECK171(w->saved && !w->windowTitle().endsWith(QLatin1String("*")),
                         "171f: project not saved before the export");

                const QJsonObject resp = rpc.call(
                        QStringLiteral("graph.export_ole"),
                        QJsonObject{ { "graph", "G171A" },
                                     { "emf_path", tmp.filePath(QStringLiteral("g171a.emf")) },
                                     { "dpi", 96 },
                                     { "include_base64", true },
                                     { "embed_scope", "project" } });
                CHECK171(Rpc171::ok(resp), "171f: graph.export_ole failed");
                pump171();
                gA = firstLayer171(w, QStringLiteral("G171A"));
                gB = firstLayer171(w, QStringLiteral("G171B"));
                CHECK171(gA && gB, "171f: graphs gone after the export");
                if (gA && gB) {
                    const QString dA = diffFonts171(beforeA, fontsOf171(gA));
                    const QString dB = diffFonts171(beforeB, fontsOf171(gB));
                    CHECK171(dA.isEmpty(), "171f: exported graph fonts changed: " << dA.toStdString());
                    CHECK171(dB.isEmpty(), "171f: other graph fonts changed: " << dB.toStdString());
                    CHECK171(MultiLayer::layerFrameRect(gA) == frameA && gA->geometry() == placeA,
                             "171f: the export moved the frame of the graph");
                    CHECK171(MultiLayer::layerFrameRect(gB) == frameB && gB->geometry() == placeB,
                             "171f: the export moved the frame of the other graph");
                }
                CHECK171(w->saved && !w->windowTitle().endsWith(QLatin1String("*")),
                         "171f: export_ole marked the saved project modified (title '"
                                 << w->windowTitle().toStdString() << "')");

                // Same with the graph-only scope and the vector preview only.
                CHECK171(Rpc171::ok(rpc.call(
                                 QStringLiteral("graph.export_ole"),
                                 QJsonObject{ { "graph", "G171B" },
                                              { "emf_path", tmp.filePath(QStringLiteral("g171b.emf")) },
                                              { "dpi", 96 },
                                              { "include_base64", false } })),
                         "171f: graph.export_ole (graph scope) failed");
                pump171();
                gB = firstLayer171(w, QStringLiteral("G171B"));
                CHECK171(gB && diffFonts171(beforeB, fontsOf171(gB)).isEmpty(),
                         "171f: graph-scope export changed the fonts");
                CHECK171(w->saved, "171f: graph-scope export marked the project modified");

                // A style preset is a requested change: the project is then modified.
                CHECK171(Rpc171::ok(rpc.call(
                                 QStringLiteral("graph.export_ole"),
                                 QJsonObject{ { "graph", "G171B" },
                                              { "emf_path", tmp.filePath(QStringLiteral("g171c.emf")) },
                                              { "dpi", 96 },
                                              { "include_base64", false },
                                              { "preset", "isij_85mm" } })),
                         "171f: graph.export_ole with preset failed");
                pump171();
                CHECK171(!w->saved, "171f: export with a style preset left the project unmodified");
            }
        }
        deleteWindow171(w);
    }

    if (g171Failures == 0)
        std::cout << "[PASS] Suite 171: Japanese UI face, window menu Alt+keys, Qt strings, "
                     "export_ole fonts\n";
    return g171Failures;
}
