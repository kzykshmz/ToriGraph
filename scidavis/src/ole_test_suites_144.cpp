#include "ole_test_common.h"
#include "AxesDialog.h"
#include "CanvasInlineTextEditor.h"
#include "GraphInspectorDock.h"
#include "TextDialog.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QTextCursor>
#include <QTextEdit>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// Suite 144: text and typeface handling from the GUI usability audit
// (docs/ToriGraph_GUI使いやすさ監査_2026-12-07.md, ranks 9, 10, 22, 23, 24, 25).
namespace {
int failures144 = 0;
#define CHECKT144(condition, message)                                                              \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 144: " << message << " (line " << __LINE__ << ")\n";        \
            ++failures144;                                                                        \
        }                                                                                         \
    } while (0)

void pumpT144(int ms = 80)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

void keyT144(QWidget *target, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QKeyEvent press(QEvent::KeyPress, key, mods);
    QCoreApplication::sendEvent(target, &press);
    QKeyEvent release(QEvent::KeyRelease, key, mods);
    QCoreApplication::sendEvent(target, &release);
}

void typeT144(QWidget *w, const QString &text)
{
    for (const QChar ch : text) {
        QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(ch));
        QApplication::sendEvent(w, &press);
        QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, QString(ch));
        QApplication::sendEvent(w, &release);
    }
}

std::string sT144(const QString &s)
{
    return s.toStdString();
}

long noteKeyT144(Graph *g, Legend *note)
{
    for (long k : g->textMarkerKeys())
        if (g->textMarker(k) == note)
            return k;
    return -1;
}

QToolButton *buttonT144(QWidget *ed, const QString &text)
{
    for (QToolButton *b : ed->findChildren<QToolButton *>())
        if (b->text() == text)
            return b;
    return nullptr;
}

//! Opens the protected unit format box of the real Axes dialog.
struct AxesDialogProbeT144 : public AxesDialog
{
    QComboBox *unitFormat() const { return boxAxisUnitFormat; }
};
} // namespace

int runSuite144TextAndFonts(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 144: text, symbols and typefaces...\n";
    failures144 = 0;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    QApplication::setQuitOnLastWindowClosed(false);
    qApp->setProperty("torigraph_noninteractive", true);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1280, 900);
    window->show();
    pumpT144();

    Table *t = window->newTable(QStringLiteral("TextT144"), 6, 3);
    for (int r = 0; t && r < 6; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r * r);
        t->setCell(r, 2, 2.0 * r);
    }
    MultiLayer *ml = t ? window->multilayerPlot(t, QStringList() << QStringLiteral("TextT144_2"),
                                                Graph::LineSymbols)
                       : nullptr;
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECKT144(g != nullptr, "test graph missing");
    if (!g) {
        delete window;
        return 1;
    }
    window->activateSubWindow(ml);
    if (!g->hasLegend())
        g->newLegend();
    pumpT144();
    const QRect anchor(300, 300, 120, 20);

    // ---------------------------------------------------------------------------------------
    // 22. B / I / x2 / x^2 take the format away on a second press; Ctrl+Z in the field undoes
    // a press.
    {
        CanvasInlineTextEditor *ed = CanvasInlineTextEditor::openForAxisTitle(g, QwtPlot::xBottom,
                                                                             anchor);
        QLineEdit *le = ed ? ed->findChild<QLineEdit *>() : nullptr;
        QToolButton *sub = ed ? ed->findChild<QToolButton *>(QStringLiteral("InlineSubscriptButton"))
                              : nullptr;
        QToolButton *bold = ed ? buttonT144(ed, QStringLiteral("B")) : nullptr;
        CHECKT144(le && sub && bold, "22: inline editor field or format buttons missing");
        if (le && sub && bold) {
            le->setText(QStringLiteral("H2O"));
            le->setSelection(1, 1);
            sub->click();
            CHECKT144(le->text() == QStringLiteral("H<sub>2</sub>O") && le->selectedText() == "2",
                      "22: subscript did not wrap the chosen character: " << sT144(le->text()));
            sub->click();
            CHECKT144(le->text() == QStringLiteral("H2O"),
                      "22: second subscript press did not take it away: " << sT144(le->text()));
            // the whole "<b>H2O</b>" selected: bold goes away again
            le->setText(QStringLiteral("<b>H2O</b>"));
            le->selectAll();
            bold->click();
            CHECKT144(le->text() == QStringLiteral("H2O"),
                      "22: bold on a bold selection did not remove it: " << sT144(le->text()));
            // no selection: the second press removes the empty pair instead of nesting
            le->setText(QStringLiteral("ab"));
            le->setCursorPosition(1);
            bold->click();
            bold->click();
            CHECKT144(le->text() == QStringLiteral("ab"),
                      "22: two presses with no selection left tags: " << sT144(le->text()));
            // Ctrl+Z in the field takes the press back
            le->setText(QStringLiteral("H2O"));
            le->setSelection(1, 1);
            sub->click();
            keyT144(le, Qt::Key_Z, Qt::ControlModifier);
            CHECKT144(le->text() == QStringLiteral("H2O"),
                      "22: Ctrl+Z did not undo the subscript press: " << sT144(le->text()));
            keyT144(le, Qt::Key_Escape);
            pumpT144();
        }
    }
    {
        Legend *note = g->newLegend(QStringLiteral("x"));
        const long key = noteKeyT144(g, note);
        CanvasInlineTextEditor *ed = key >= 0
                ? CanvasInlineTextEditor::openForLegendOrText(g, key, -1, anchor)
                : nullptr;
        QPlainTextEdit *te = ed ? ed->findChild<QPlainTextEdit *>() : nullptr;
        QToolButton *sup =
                ed ? ed->findChild<QToolButton *>(QStringLiteral("InlineSuperscriptButton")) : nullptr;
        CHECKT144(te && sup, "22: text annotation editor or x^2 button missing");
        if (te && sup) {
            te->setPlainText(QStringLiteral("m2\nline"));
            QTextCursor c = te->textCursor();
            c.setPosition(1);
            c.setPosition(2, QTextCursor::KeepAnchor);
            te->setTextCursor(c);
            sup->click();
            CHECKT144(te->toPlainText() == QStringLiteral("m<sup>2</sup>\nline"),
                      "22: x^2 in the text box: " << sT144(te->toPlainText()));
            sup->click();
            CHECKT144(te->toPlainText() == QStringLiteral("m2\nline"),
                      "22: second x^2 press in the text box: " << sT144(te->toPlainText()));
            sup->click();
            te->undo();
            CHECKT144(te->toPlainText() == QStringLiteral("m2\nline"),
                      "22: undo in the text box: " << sT144(te->toPlainText()));
            keyT144(te, Qt::Key_Escape);
            pumpT144();
        }
    }

    // ---------------------------------------------------------------------------------------
    // 23. The inline editor offers the same symbols as the inspector, plus Å and ×.
    {
        CanvasInlineTextEditor *ed = CanvasInlineTextEditor::openForAxisTitle(g, QwtPlot::yLeft,
                                                                             anchor);
        QToolButton *greek =
                ed ? ed->findChild<QToolButton *>(QStringLiteral("InlineGreekButton")) : nullptr;
        QLineEdit *le = ed ? ed->findChild<QLineEdit *>() : nullptr;
        CHECKT144(greek && greek->menu() && le, "23: no Greek symbol menu in the inline editor");
        if (greek && greek->menu() && le) {
            QStringList syms;
            QAction *lambda = nullptr;
            for (QAction *a : greek->menu()->actions()) {
                syms << a->data().toString();
                if (a->data().toString() == QStringLiteral("λ"))
                    lambda = a;
            }
            for (const QString &want :
                 { QStringLiteral("α"), QStringLiteral("λ"), QStringLiteral("ρ"),
                   QStringLiteral("Å"), QStringLiteral("×"), QStringLiteral("Ω"),
                   QStringLiteral("φ"), QStringLiteral("τ") })
                CHECKT144(syms.contains(want), "23: symbol missing from the menu: " << sT144(want));
            CHECKT144(syms.size() >= 16, "23: fewer symbols than the inspector offers");
            le->setText(QStringLiteral("Wavelength "));
            le->end(false);
            if (lambda)
                lambda->trigger();
            CHECKT144(le->text() == QStringLiteral("Wavelength λ"),
                      "23: choosing lambda did not insert it: " << sT144(le->text()));
        }
        if (le)
            keyT144(le, Qt::Key_Escape);
        pumpT144();
    }

    // ---------------------------------------------------------------------------------------
    // 25. m^2 / T_m become super/subscripts in every text when an edit is confirmed; an
    // existing text with a literal ^ or _ is left alone when it is only opened.
    {
        Legend *note = g->newLegend(QStringLiteral("a^2 b_c"));
        const long key = noteKeyT144(g, note);
        CanvasInlineTextEditor *ed =
                key >= 0 ? CanvasInlineTextEditor::openForLegendOrText(g, key, -1, anchor) : nullptr;
        QLabel *hint = ed ? ed->findChild<QLabel *>(QStringLiteral("InlineEditorMarkupHint")) : nullptr;
        CHECKT144(hint && hint->isVisible() && hint->text().contains(QStringLiteral("^2"))
                          && hint->text().contains(QStringLiteral("_m")),
                  "25: no ^2 / _m hint under the inline field");
        QPlainTextEdit *te = ed ? ed->findChild<QPlainTextEdit *>() : nullptr;
        if (te)
            keyT144(te, Qt::Key_Return); // unchanged
        pumpT144();
        Legend *after = g->textMarker(key);
        CHECKT144(after && after->text() == QStringLiteral("a^2 b_c"),
                  "25: an unedited text was converted: " << (after ? sT144(after->text()) : "-"));

        ed = key >= 0 ? CanvasInlineTextEditor::openForLegendOrText(g, key, -1, anchor) : nullptr;
        te = ed ? ed->findChild<QPlainTextEdit *>() : nullptr;
        if (te) {
            te->setPlainText(QStringLiteral("Area (m^2), T_m"));
            keyT144(te, Qt::Key_Return);
        }
        pumpT144();
        after = g->textMarker(key);
        CHECKT144(after && after->text() == QStringLiteral("Area (m<sup>2</sup>), T<sub>m</sub>"),
                  "25: text annotation not converted: " << (after ? sT144(after->text()) : "-"));

        // graph title
        ed = CanvasInlineTextEditor::openForPlotTitle(g, anchor);
        QLineEdit *le = ed ? ed->findChild<QLineEdit *>() : nullptr;
        if (le) {
            le->setText(QStringLiteral("x^2"));
            keyT144(le, Qt::Key_Return);
        }
        pumpT144();
        CHECKT144(g->plotWidget()->title().text() == QStringLiteral("x<sup>2</sup>"),
                  "25: graph title not converted: " << sT144(g->plotWidget()->title().text()));

        // legend line
        Legend *leg = g->legend();
        const long legKey = noteKeyT144(g, leg);
        ed = legKey >= 0 ? CanvasInlineTextEditor::openForLegendOrText(g, legKey, 0, anchor)
                         : nullptr;
        le = ed ? ed->findChild<QLineEdit *>() : nullptr;
        if (le) {
            le->setText(QStringLiteral("T_m"));
            keyT144(le, Qt::Key_Return);
        }
        pumpT144();
        CHECKT144(g->legend() && g->legend()->text().contains(QStringLiteral("T<sub>m</sub>")),
                  "25: legend line not converted: "
                          << (g->legend() ? sT144(g->legend()->text()) : "-"));

        // the full text dialog: only a changed text is converted
        {
            TextDialog td(TextDialog::TextMarker, window, Qt::Widget);
            QString emitted;
            QObject::connect(&td, &TextDialog::values,
                             [&emitted](const QString &txt, int, int, const QFont &,
                                        const QColor &, const QColor &) { emitted = txt; });
            td.setText(QStringLiteral("a^2"));
            QMetaObject::invokeMethod(&td, "apply", Qt::DirectConnection);
            CHECKT144(emitted == QStringLiteral("a^2"),
                      "25: dialog converted an unchanged text: " << sT144(emitted));
            QTextEdit *box = td.findChild<QTextEdit *>();
            if (box)
                box->setPlainText(QStringLiteral("a^2 T_m"));
            QMetaObject::invokeMethod(&td, "apply", Qt::DirectConnection);
            CHECKT144(emitted == QStringLiteral("a<sup>2</sup> T<sub>m</sub>"),
                      "25: dialog did not convert a typed text: " << sT144(emitted));
        }
    }

    // ---------------------------------------------------------------------------------------
    // 24. The Axes dialog rewrites typed titles into the chosen unit format, as the inspector.
    {
        g->setAxisTitleAuto(QwtPlot::xBottom, false);
        g->setAxisTitle(QwtPlot::xBottom, QStringLiteral("Stress (MPa)"));
        g->setAxisTitleAuto(QwtPlot::yLeft, false);
        g->setAxisTitle(QwtPlot::yLeft, QStringLiteral("Strain [%]"));
        g->setAxisTitleAuto(QwtPlot::xBottom, false);
        g->setAxisTitleAuto(QwtPlot::yLeft, false);
        {
            AxesDialogProbeT144 dlg;
            dlg.setGraph(g);
            QComboBox *fmt = dlg.unitFormat();
            CHECKT144(fmt != nullptr, "24: unit format box missing");
            if (fmt) {
                fmt->setCurrentIndex(fmt->currentIndex() == 1 ? 0 : 1);
                if (fmt->currentIndex() != 1)
                    fmt->setCurrentIndex(1);
                bool ok = false;
                QMetaObject::invokeMethod(&dlg, "updatePlot", Qt::DirectConnection,
                                          Q_RETURN_ARG(bool, ok));
                CHECKT144(ok, "24: updatePlot failed");
            }
        }
        pumpT144();
        g = ml->activeGraph();
        CHECKT144(g->axisTitle(QwtPlot::xBottom) == QStringLiteral("Stress / MPa"),
                  "24: typed x title not rewritten by the Axes dialog: "
                          << sT144(g->axisTitle(QwtPlot::xBottom)));
        CHECKT144(g->axisTitle(QwtPlot::yLeft) == QStringLiteral("Strain / %"),
                  "24: typed y title (another row) not rewritten: "
                          << sT144(g->axisTitle(QwtPlot::yLeft)));
        CHECKT144(Graph::rewriteTitleUnitFormat(QStringLiteral("Count (a.u.)"),
                                                Column::UnitFormat::ISIJSlash)
                                  == QStringLiteral("Count (a.u.)")
                          && Graph::rewriteTitleUnitFormat(QStringLiteral("Stress / MPa"),
                                                           Column::UnitFormat::Bracket)
                                  == QStringLiteral("Stress [MPa]"),
                  "24: shared unit rewrite");
    }

    // ---------------------------------------------------------------------------------------
    // 9. Choosing the typeface already shown applies it again (legend in another typeface is
    // brought in line); switching the scope box alone rewrites nothing.
    GraphInspectorDock *dock = window->graphInspectorDock();
    CHECKT144(dock != nullptr, "inspector missing");
    if (dock) {
        dock->setTargetMultiLayer(ml, true);
        dock->setCollapsedRail(false);
        dock->show();
        g = ml->activeGraph();
        for (int a = 0; a < 4; ++a) {
            QFont f = g->axisTitleFont(a);
            f.setFamily(QStringLiteral("Arial"));
            g->setAxisTitleFont(a, f);
            QFont n = g->axisFont(a);
            n.setFamily(QStringLiteral("Arial"));
            g->setAxisFont(a, n);
        }
        QFont lf = g->legend()->font();
        lf.setFamily(QStringLiteral("Times New Roman"));
        g->legend()->setFont(lf);
        g->setCurrentSelection(
                Graph::GraphSelection { Graph::GraphSelection::Axis, QwtPlot::yLeft, -1 });
        dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
        pumpT144(150);
        auto *family = dock->findChild<QComboBox *>(QStringLiteral("InspectorFontFamily"));
        auto *scope = dock->findChild<QComboBox *>(QStringLiteral("InspectorFontScope"));
        CHECKT144(family && scope, "9: typeface controls missing");
        if (family && scope) {
            scope->setCurrentIndex(scope->findData(1));
            pumpT144();
            g = ml->activeGraph();
            CHECKT144(g->legend()->font().family() == QLatin1String("Times New Roman")
                              && g->axisTitleFont(QwtPlot::xBottom).family() == QLatin1String("Arial"),
                      "9: switching the scope box changed a typeface");
            scope->setCurrentIndex(scope->findData(0));
            pumpT144();
            CHECKT144(family->currentData().toString() == QLatin1String("Arial"),
                      "9: the box does not show the axes' typeface: "
                              << sT144(family->currentData().toString()));
            emit family->activated(family->currentIndex());
            pumpT144(200);
            g = ml->activeGraph();
            CHECKT144(g->legend() && g->legend()->font().family() == QLatin1String("Arial"),
                      "9: choosing the shown typeface did not bring the legend in line: "
                              << (g->legend() ? sT144(g->legend()->font().family()) : "-"));
        }

        // -----------------------------------------------------------------------------------
        // 25 (inspector): the graph title typed in the inspector gets the same conversion.
        g->setCurrentSelection(Graph::GraphSelection { Graph::GraphSelection::PlotTitle, -1, -1 });
        dock->switchToInspectorPage(GraphInspectorDock::PageTabLegend);
        pumpT144(150);
        auto *titleEdit = dock->findChild<QLineEdit *>(QStringLiteral("InspectorPlotTitleEdit"));
        CHECKT144(titleEdit != nullptr, "25: inspector graph title field missing");
        if (titleEdit) {
            titleEdit->setFocus();
            titleEdit->selectAll();
            typeT144(titleEdit, QStringLiteral("y^2 T_m"));
            keyT144(titleEdit, Qt::Key_Return);
            pumpT144(200);
            g = ml->activeGraph();
            CHECKT144(g->plotWidget()->title().text()
                              == QStringLiteral("y<sup>2</sup> T<sub>m</sub>"),
                      "25: inspector graph title not converted: "
                              << sT144(g->plotWidget()->title().text()));
        }
    }

    // ---------------------------------------------------------------------------------------
    // 10. "All Panels": the typed axis title stays with its panel; sizes still go to all.
    if (dock) {
        Graph *gA = ml->activeGraph();
        Graph *gB = ml->addLayer(520, 60, 360, 300);
        CHECKT144(gB != nullptr, "10: second panel missing");
        if (gA && gB) {
            gB->insertCurve(t, QStringLiteral("TextT144_3"), Graph::LineSymbols);
            gA->setAxisTitleAuto(QwtPlot::yLeft, false);
            gA->setAxisTitle(QwtPlot::yLeft, QStringLiteral("σ"));
            gB->setAxisTitleAuto(QwtPlot::yLeft, false);
            gB->setAxisTitle(QwtPlot::yLeft, QStringLiteral("ε"));
            ml->setActiveGraph(gA);
            window->activateSubWindow(ml);
            dock->setTargetMultiLayer(ml, true);
            pumpT144(150);
            const auto pills =
                    dock->findChildren<QToolButton *>(QStringLiteral("InspectorScopePillBtn"));
            CHECKT144(pills.size() >= 2, "10: all-panels button missing");
            if (pills.size() >= 2)
                pills.at(1)->click();
            gA->setCurrentSelection(
                    Graph::GraphSelection { Graph::GraphSelection::Axis, QwtPlot::yLeft, -1 });
            dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
            pumpT144(150);
            auto *axisTitle = dock->findChild<QLineEdit *>(QStringLiteral("InspectorAxisTitleEdit"));
            CHECKT144(axisTitle != nullptr, "10: axis title field missing");
            if (axisTitle) {
                axisTitle->setFocus();
                axisTitle->selectAll();
                typeT144(axisTitle, QStringLiteral("σ (MPa)"));
                keyT144(axisTitle, Qt::Key_Return);
                pumpT144(200);
                const auto layers = ml->layersList();
                CHECKT144(layers.size() >= 2
                                  && layers.at(0)->axisTitle(QwtPlot::yLeft)
                                          == QStringLiteral("σ (MPa)"),
                          "10: the typed title did not reach its own panel");
                CHECKT144(layers.size() >= 2
                                  && layers.at(1)->axisTitle(QwtPlot::yLeft)
                                          == QStringLiteral("ε"),
                          "10: All Panels copied the title text to another panel: "
                                  << (layers.size() >= 2
                                              ? sT144(layers.at(1)->axisTitle(QwtPlot::yLeft))
                                              : "-"));
            }
            auto *titlePt = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorAxisTitleSize"));
            if (titlePt) {
                const double pt = titlePt->value() + 3.0;
                titlePt->setValue(pt);
                pumpT144(200);
                const auto layers = ml->layersList();
                CHECKT144(layers.size() >= 2
                                  && std::fabs(layers.at(1)->axisTitleFont(QwtPlot::yLeft).pointSizeF()
                                               - pt)
                                          < 0.01,
                          "10: All Panels no longer carries the title size");
            }
            if (pills.size() >= 2)
                pills.at(0)->click();
        }
    }

    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);
    if (failures144 == 0) {
        std::cout << "[PASS] Suite 144 text and typefaces passed\n";
        return 0;
    }
    std::cerr << "[FAIL] Suite 144: " << failures144 << " check(s) failed\n";
    return 1;
}
