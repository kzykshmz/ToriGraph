/***************************************************************************
    File                 : ole_test_suites_250.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 250: figures, windows, files and settings (review round 12).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "CanvasInlineTextEditor.h"
#include "Graph.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "Table.h"

#include <QElapsedTimer>
#include <QPainter>

#include <qwt_plot_canvas.h>
#include <qwt_text.h>

namespace {
int g250Failures = 0;

void check250(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g250Failures;
    std::cerr << "Suite 250 FAIL: " << what.toStdString() << std::endl;
}

void pump250(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win250
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win250(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump250();
    }
    ~Win250()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};

QImage drawn250(const QString &text)
{
    QwtText t(text);
    t.setFont(QFont(QStringLiteral("Arial"), 14));
    t.setRenderFlags(Qt::AlignLeft | Qt::AlignTop);
    const QSize s = t.textSize();
    QImage img(s + QSize(8, 8), QImage::Format_RGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    t.draw(&p, QRect(QPoint(4, 4), s));
    return img;
}

//! a) A "<" that starts no tag is a character of a text with markup, before and after the tags.
void literalLess250()
{
    const QList<QPair<QString, QString>> cases = {
        { "<i>p</i> < 0.05, n = 5", "<i>p</i> &lt; 0.05, n = 5" },
        { "T<sub>g</sub> < T < T<sub>m</sub>", "T<sub>g</sub> &lt; T &lt; T<sub>m</sub>" },
        { "<i>c</i> along <111> / mm", "<i>c</i> along &lt;111> / mm" },
        { "b = <i>a</i>/2<110>", "b = <i>a</i>/2&lt;110>" },
        { "0.1 < <i>x</i> < 0.5", "0.1 &lt; <i>x</i> &lt; 0.5" },
        { "<c+a> and <a> in <b>Mg</b>", "&lt;c+a> and &lt;a> in <b>Mg</b>" },
        { "a < b > c, <i>d</i>", "a &lt; b > c, <i>d</i>" },
        { "5 < 7\nT<sub>c</sub> <3 K", "5 &lt; 7<br>T<sub>c</sub> &lt;3 K" },
    };
    for (const auto &c : cases) {
        check250(Plot::hasRichText(c.first), "a: rich: " + c.first);
        check250(drawn250(c.first) == drawn250(c.second), "a: drawn in full: " + c.first);
    }
    for (const char *plain : { "p < 0.05", "<111>", "1 < 2 > 0", "<a> slip", "<c+a> slip",
                               "a < b > c", "x</i>", "x <y", "T & U" })
        check250(!Plot::hasRichText(plain), QString("a: plain text: ") + plain);

    // Markup that was drawn before reaches the engine unchanged.
    for (const char *html : {
                 "H<sub>2</sub>O", "a &lt; b", "a<br>b", "a<br/>b<br />c", "<B>x</B >",
                 "<font color=\"#ff0000\" face='MS (x) > y'>r</font>", "<font color=red>r</font>",
                 "<span style=\"white-space:nowrap;\">x<sup>2</sup></span>",
                 "<a href=\"x\">y</a>", "<td nowrap>x</td>", "<img src=\"a.png\" />",
                 "<!-- c --><p>x</p>",
                 "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0//EN\" \"http://w/s.dtd\"><html>"
                 "<head><meta name=\"qrichtext\" content=\"1\" /><style type=\"text/css\">"
                 "p, li { white-space: pre-wrap; }</style></head><body style=\" font-size:9pt;\">"
                 "<p style=\"margin:0px;\"><span style=\" font-style:italic;\">x</span></p></body>"
                 "</html>" }) {
        check250(Plot::hasRichText(html), QString("a: markup: ") + html);
        check250(Plot::richTextHtml(html) == QLatin1String(html), QString("a: unchanged: ") + html);
    }
    // Every tag Qt draws is known.
    for (const char *name :
         { "address", "b", "big", "blockquote", "body", "br", "caption", "center", "cite", "code",
           "dd", "dfn", "div", "dl", "dt", "em", "font", "h1", "h6", "head", "hr", "html", "i",
           "img", "kbd", "li", "link", "meta", "nobr", "ol", "p", "pre", "qt", "s", "samp",
           "script", "small", "span", "strong", "style", "sub", "sup", "table", "tbody", "td",
           "tfoot", "th", "thead", "title", "tr", "tt", "u", "ul", "var" })
        check250(Plot::hasRichText(QStringLiteral("<%1>").arg(name)), QString("a: tag ") + name);
}

//! b) The Text dialog and the editor on the canvas give back the text they were given.
void parenthesisRoundTrip250()
{
    for (const char *html :
         { "<b>a)</b> As-cast<sup>1)</sup> (T6)", "see <sup>2)</sup> x", "<b>(</b>x",
           "<i>)(</i>", "<b>(<sup>a)</sup></b>", "<b>x (<i>a</i>)</b> <u>(b</u>",
           "<sub>(1</sub><sub>2</sub>", "<font color=\"#ff0000\">1)</font>",
           "<font face=\"Arial\">(</font>", "<font size=\"5\">big</font>",
           "<b>(a)</b> H<sub>2</sub>O" }) {
        const QString shown = CanvasInlineTextEditor::htmlToOriginRichText(html);
        const QString back = CanvasInlineTextEditor::normalizeTypedRichText(shown);
        check250(back == QLatin1String(html),
                 QString("b: %1 -> %2 -> %3").arg(QLatin1String(html), shown, back));
    }
    check250(CanvasInlineTextEditor::htmlToOriginRichText("<b>(a)</b> H<sub>2</sub>O")
                     == QLatin1String("\\b((a)) H\\-(2)O"),
             "b: balanced text is shown with the escapes");
}

//! c) The automatic legend entry follows the name of the column, however long it is.
void legendFollowsName250(ApplicationWindow *w, const QString &lang)
{
    const QString rich = "Precipitate diameter, <i>d</i><sub>eq</sub> (T73)";
    const QString wide = "2024-T3 (solution treated at 495 C, water quenched, naturally aged)";
    Table *t = w->newTable(3, 3, "S250Leg_" + lang, "");
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c)
            t->setCell(r, c, double((r + 1) * (c + 1)));
    }
    t->setColLongName(1, "7075-T6");
    t->setColLongName(2, "7075-T73");
    for (const bool outside : { false, true }) {
        t->setColLongName(2, "7075-T73");
        MultiLayer *ml = w->multilayerPlot(
                t, QStringList() << t->colName(1) << t->colName(2), Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check250(g && g->legend(), "c: the graph has a legend");
        if (!g || !g->legend())
            return;
        g->placeLegendAnchor(outside ? Graph::LegendOutsideRight : Graph::LegendTopRight);
        pump250();
        const QString where = outside ? QString(" (outside)") : QString();
        const int frame = g->plotWidget()->canvas()->width();
        const QString last = outside ? QString("7075-T73 aged") : rich;
        for (const QString &name : { rich, wide, QString("7075-T73"), last }) {
            t->setColLongName(2, name);
            g->refreshAutoAxisTitlesFromColumns();
            pump250();
            const QString text = g->legend()->text();
            check250(text.contains("\\c{2}" + name), "c: the legend says " + text + where);
        }
        // The entry fits, so all of it is visible.
        const QRect r = g->legend()->rect();
        const QRect canvas = g->plotWidget()->canvas()->rect();
        const int room = outside
                ? g->plotWidget()->width() - g->plotWidget()->canvas()->x() + 2
                : canvas.width() + 16;
        check250(3 * canvas.width() >= frame, "c: the frame keeps its size" + where);
        check250(r.left() >= 0 && r.right() <= room,
                 QString("c: legend %1..%2 of %3").arg(r.left()).arg(r.right()).arg(room) + where);

        // A short name chosen for the legend is not replaced by a name too wide for the frame.
        if (!outside) {
            const QString chosen = QString(g->legend()->text())
                                           .replace("\\c{2}" + rich, "\\c{2}" + t->colLabel(2));
            g->legend()->setText(chosen);
            t->setColLongName(2, wide);
            g->refreshAutoAxisTitlesFromColumns();
            check250(g->legend()->text() == chosen, "c: chosen name kept: " + g->legend()->text());
        }
        ml->askOnCloseEvent(false);
        ml->close();
        pump250();
    }
}

//! d) After a preset a time axis keeps two labelled ticks, whatever the record's start and length.
//! e) The minor ticks of a preset stay when a cell is edited.
void presetTicks250(ApplicationWindow *w, const QString &lang)
{
    const QList<QPair<int, int>> records = { { 8, 2 }, { 8, 24 }, { 9, 120 }, { 0, 24 }, { 9, 36 } };
    for (int k = 0; k < records.size(); ++k) {
        Table *t = w->newTable(41, 2, QString("S250Day%1_%2").arg(k).arg(lang), "");
        t->column(0)->setColumnMode(SciDAVis::ColumnMode::DateTime);
        const QDateTime start(QDate(2026, 11, 3), QTime(records[k].first, 0));
        for (int r = 0; r < 41; ++r) {
            t->column(0)->setDateTimeAt(r, start.addSecs(records[k].second * 90 * r));
            t->setCell(r, 1, std::sqrt(double(r)));
        }
        for (const char *preset : { "isij_85mm", "lab_slide_83mm" }) {
            MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check250(g, "d: graph");
            if (!g)
                return;
            ml->applyStylePresetById(preset);
            pump250();
            const QwtScaleDiv *div = g->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
            const int ticks = div->ticks(QwtScaleDiv::MajorTick).size();
            check250(ticks >= 2 && ticks <= 4,
                     QString("d: %1 h from %2:00, preset %3: %4 ticks")
                             .arg(records[k].second).arg(records[k].first).arg(preset).arg(ticks));
            ml->askOnCloseEvent(false);
            ml->close();
        }
    }

    for (const double scale : { 1.0, 10.0 }) { // steps of 5 and 50
        Table *t = w->newTable(20, 2, QString("S250Min%1_%2").arg(scale).arg(lang), "");
        for (int r = 0; r < 20; ++r) {
            t->setCell(r, 0, scale * (r + 1));
            t->setCell(r, 1, 2.5 * (r + 1) + 3);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check250(g, "e: graph");
        if (!g)
            return;
        ml->applyStylePresetById("isij_85mm");
        const auto minors = [&](int axis) {
            const QwtScaleDiv *div = g->plotWidget()->axisScaleDiv(axis);
            return div->ticks(QwtScaleDiv::MinorTick).size()
                    + div->ticks(QwtScaleDiv::MediumTick).size();
        };
        for (const int axis : { int(QwtPlot::xBottom), int(QwtPlot::yLeft) })
            check250(minors(axis) >= 3, "e: minor ticks of the preset");
        t->setCell(3, 1, 12.0);
        w->updateCurves(t, t->colName(1));
        pump250();
        for (const int axis : { int(QwtPlot::xBottom), int(QwtPlot::yLeft) })
            check250(minors(axis) >= 3,
                     QString("e: axis %1 has %2 minor ticks after the edit").arg(axis).arg(minors(axis)));
        ml->askOnCloseEvent(false);
        ml->close();
    }
}
} // namespace

int runSuite250ReviewScreens(ApplicationWindow *mw)
{
    g250Failures = 0;
    if (!mw)
        return 1;
    literalLess250();
    parenthesisRoundTrip250();
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win250 win(lang);
        legendFollowsName250(win.w, lang);
        presetTicks250(win.w, lang);
    }
    if (g250Failures == 0)
        std::cout << "[PASS] Suite 250 passed.\n";
    return g250Failures == 0 ? 0 : 1;
}
