/***************************************************************************
    File                 : CanvasInlineTextEditor.cpp
    Project              : ToriGraph
    Description          : Frameless inline rich-text popup editor for titles,
                           legend items, and text annotations on 2D graphs
 ***************************************************************************/
#include "CanvasInlineTextEditor.h"

#include "Graph.h"
#include "GraphMiniToolbar.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "UxNavigation.h"

#include <QApplication>
#include <QCloseEvent>
#include <QFont>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScreen>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <qwt_plot.h>
#include <qwt_text.h>

QPointer<CanvasInlineTextEditor> CanvasInlineTextEditor::s_active = nullptr;

namespace {
static QStringList splitLegendLinesPreservingEmpty(const QString &raw)
{
    QString norm = raw;
    norm.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    norm.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (norm.isEmpty())
        return QStringList{ QString() };
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    return norm.split('\n', Qt::KeepEmptyParts);
#else
    return norm.split('\n', QString::KeepEmptyParts);
#endif
}

static void splitLegendRowToken(Graph *graph, const QString &rawLine, QString &outPrefix,
                                QString &outCleanText, bool &outHadPlaceholder,
                                QString &outPlaceholderTail)
{
    outPrefix.clear();
    outCleanText = rawLine;
    outHadPlaceholder = false;
    outPlaceholderTail.clear();

    static const QRegularExpression symTokenRe(
            QStringLiteral("^(\\s*(?:\\\\c\\{(\\d+)\\}|\\\\l\\((\\d+)\\)|\\\\p\\{(\\d+)\\})\\s*)"));
    static const QRegularExpression purePlaceholderRe(QStringLiteral("^%\\((\\d+)\\)$"));
    static const QRegularExpression leadingPlaceholderRe(QStringLiteral("^(\\s*%\\((\\d+)\\)\\s*)"));

    const QRegularExpressionMatch symMatch = symTokenRe.match(rawLine);
    if (symMatch.hasMatch()) {
        outPrefix = symMatch.captured(1);
        const QString remainder = rawLine.mid(outPrefix.length());
        const QRegularExpressionMatch phMatch = purePlaceholderRe.match(remainder.trimmed());
        if (phMatch.hasMatch()) {
            const int oneBased = phMatch.captured(1).toInt();
            if (graph && oneBased >= 1 && oneBased <= graph->curves()) {
                if (const QwtPlotCurve *cv = graph->curve(oneBased - 1)) {
                    outCleanText = cv->title().text();
                    outHadPlaceholder = true;
                    outPlaceholderTail = remainder;
                    return;
                }
            }
        }
        outCleanText = remainder;
        return;
    }

    const QRegularExpressionMatch purePh = purePlaceholderRe.match(rawLine.trimmed());
    if (purePh.hasMatch()) {
        const int oneBased = purePh.captured(1).toInt();
        if (graph && oneBased >= 1 && oneBased <= graph->curves()) {
            if (const QwtPlotCurve *cv = graph->curve(oneBased - 1)) {
                outCleanText = cv->title().text();
                outHadPlaceholder = true;
                outPlaceholderTail = rawLine;
                return;
            }
        }
    }

    const QRegularExpressionMatch leadPh = leadingPlaceholderRe.match(rawLine);
    if (leadPh.hasMatch() && leadPh.capturedLength(1) < rawLine.length()) {
        outPrefix = leadPh.captured(1);
        outCleanText = rawLine.mid(outPrefix.length());
    }
}
} // namespace

namespace {
QChar originGreekChar(QChar ch)
{
    switch (ch.unicode()) {
    case 'a': return QChar(0x03B1); // alpha
    case 'b': return QChar(0x03B2); // beta
    case 'c': return QChar(0x03C7); // chi
    case 'd': return QChar(0x03B4); // delta
    case 'e': return QChar(0x03B5); // epsilon
    case 'f': return QChar(0x03C6); // phi
    case 'g': return QChar(0x03B3); // gamma
    case 'h': return QChar(0x03B7); // eta
    case 'i': return QChar(0x03B9); // iota
    case 'j': return QChar(0x03D1); // vartheta
    case 'k': return QChar(0x03BA); // kappa
    case 'l': return QChar(0x03BB); // lambda
    case 'm': return QChar(0x03BC); // mu
    case 'n': return QChar(0x03BD); // nu
    case 'o': return QChar(0x03BF); // omicron
    case 'p': return QChar(0x03C0); // pi
    case 'q': return QChar(0x03B8); // theta
    case 'r': return QChar(0x03C1); // rho
    case 's': return QChar(0x03C3); // sigma
    case 't': return QChar(0x03C4); // tau
    case 'u': return QChar(0x03C5); // upsilon
    case 'v': return QChar(0x03D6); // varpi
    case 'w': return QChar(0x03C9); // omega
    case 'x': return QChar(0x03BE); // xi
    case 'y': return QChar(0x03C8); // psi
    case 'z': return QChar(0x03B6); // zeta
    case 'A': return QChar(0x0391);
    case 'B': return QChar(0x0392);
    case 'C': return QChar(0x03A7);
    case 'D': return QChar(0x0394); // Delta
    case 'E': return QChar(0x0395);
    case 'F': return QChar(0x03A6); // Phi
    case 'G': return QChar(0x0393); // Gamma
    case 'H': return QChar(0x0397);
    case 'I': return QChar(0x0399);
    case 'J': return QChar(0x03D2);
    case 'K': return QChar(0x039A);
    case 'L': return QChar(0x039B); // Lambda
    case 'M': return QChar(0x039C);
    case 'N': return QChar(0x039D);
    case 'O': return QChar(0x039F);
    case 'P': return QChar(0x03A0); // Pi
    case 'Q': return QChar(0x0398); // Theta
    case 'R': return QChar(0x03A1);
    case 'S': return QChar(0x03A3); // Sigma
    case 'T': return QChar(0x03A4);
    case 'U': return QChar(0x03A5);
    case 'V': return QChar(0x03C2);
    case 'W': return QChar(0x03A9); // Omega
    case 'X': return QChar(0x039E); // Xi
    case 'Y': return QChar(0x03A8); // Psi
    case 'Z': return QChar(0x0396);
    default: return ch;
    }
}

QString resolveOriginColorSpec(const QString &spec)
{
    const QString s = spec.trimmed();
    if (s.isEmpty())
        return QString();
    bool ok = false;
    const int idx = s.toInt(&ok);
    if (ok) {
        static const char *const kPalette[] = {
            "#000000", "#000000", "#FF0000", "#008000", "#0000FF", "#00FFFF",
            "#FF00FF", "#FFFF00", "#808000", "#000080", "#800080", "#800000",
            "#808080", "#008080", "#0000A0", "#FF8000", "#00FF00"
        };
        const int count = int(sizeof(kPalette) / sizeof(kPalette[0]));
        if (idx >= 0 && idx < count)
            return QString::fromLatin1(kPalette[idx]);
        if (idx >= 1)
            return QString::fromLatin1(kPalette[((idx - 1) % (count - 1)) + 1]);
    }
    if (QColor::isValidColor(s))
        return QColor(s).name(QColor::HexRgb);
    return QString();
}

int findMatchingParen(const QString &s, int openPos)
{
    int depth = 1;
    int j = openPos + 1;
    const int n = s.length();
    while (j < n && depth > 0) {
        if (s[j] == QLatin1Char('('))
            ++depth;
        else if (s[j] == QLatin1Char(')'))
            --depth;
        if (depth > 0)
            ++j;
    }
    return (depth == 0 && j < n) ? j : -1;
}

QString convertGreekInner(const QString &inner)
{
    QString out;
    out.reserve(inner.size());
    const int n = inner.size();
    int i = 0;
    while (i < n) {
        if (inner[i] == QLatin1Char('\\') && i + 2 < n && inner[i + 2] == QLatin1Char('(')) {
            const int closeIdx = findMatchingParen(inner, i + 2);
            if (closeIdx > i + 2) {
                out += CanvasInlineTextEditor::normalizeOriginRichText(
                        inner.mid(i, closeIdx - i + 1));
                i = closeIdx + 1;
                continue;
            }
        }
        out.append(originGreekChar(inner[i]));
        ++i;
    }
    return out;
}
} // namespace

QString CanvasInlineTextEditor::normalizeOriginRichText(const QString &input)
{
    QString out;
    out.reserve(input.size() + 16);

    const int n = input.length();
    int i = 0;
    while (i < n) {
        if (input[i] == QLatin1Char('\\') && i + 1 < n) {
            const QChar code = input[i + 1];

            // \f:fontName(text)
            if (code == QLatin1Char('f') && i + 2 < n && input[i + 2] == QLatin1Char(':')) {
                const int openIdx = input.indexOf(QLatin1Char('('), i + 3);
                if (openIdx > i + 3) {
                    const int closeIdx = findMatchingParen(input, openIdx);
                    if (closeIdx > openIdx) {
                        QString fontName = input.mid(i + 3, openIdx - (i + 3)).trimmed();
                        fontName.remove(QLatin1Char('"'));
                        const QString inner = input.mid(openIdx + 1, closeIdx - openIdx - 1);
                        if (!fontName.isEmpty()) {
                            out += QStringLiteral("<font face=\"%1\">%2</font>")
                                           .arg(fontName.toHtmlEscaped(),
                                                normalizeOriginRichText(inner));
                        } else {
                            out += normalizeOriginRichText(inner);
                        }
                        i = closeIdx + 1;
                        continue;
                    }
                }
            }

            // \c<index>(text) or \c(color)(text) or \c(color, text) (preserve \c{k} curve tokens!)
            if (code == QLatin1Char('c') && i + 2 < n && input[i + 2] != QLatin1Char('{')) {
                if (input[i + 2] == QLatin1Char('(')) {
                    const int close1 = findMatchingParen(input, i + 2);
                    if (close1 > i + 2) {
                        const QString arg1 = input.mid(i + 3, close1 - (i + 3));
                        if (close1 + 1 < n && input[close1 + 1] == QLatin1Char('(')) {
                            const int close2 = findMatchingParen(input, close1 + 1);
                            if (close2 > close1 + 1) {
                                const QString col = resolveOriginColorSpec(arg1);
                                const QString inner = input.mid(close1 + 2, close2 - close1 - 2);
                                if (!col.isEmpty()) {
                                    out += QStringLiteral("<font color=\"%1\">%2</font>")
                                                   .arg(col.toHtmlEscaped(),
                                                        normalizeOriginRichText(inner));
                                    i = close2 + 1;
                                    continue;
                                }
                            }
                        }
                        const int commaIdx = arg1.indexOf(QLatin1Char(','));
                        if (commaIdx > 0) {
                            const QString col = resolveOriginColorSpec(arg1.left(commaIdx));
                            if (!col.isEmpty()) {
                                const QString inner = arg1.mid(commaIdx + 1).trimmed();
                                out += QStringLiteral("<font color=\"%1\">%2</font>")
                                               .arg(col.toHtmlEscaped(),
                                                    normalizeOriginRichText(inner));
                                i = close1 + 1;
                                continue;
                            }
                        }
                    }
                } else {
                    int k = i + 2;
                    while (k < n && input[k].isDigit())
                        ++k;
                    if (k > i + 2 && k < n && input[k] == QLatin1Char('(')) {
                        const int closeIdx = findMatchingParen(input, k);
                        if (closeIdx > k) {
                            const QString col = resolveOriginColorSpec(input.mid(i + 2, k - (i + 2)));
                            const QString inner = input.mid(k + 1, closeIdx - k - 1);
                            if (!col.isEmpty()) {
                                out += QStringLiteral("<font color=\"%1\">%2</font>")
                                               .arg(col.toHtmlEscaped(),
                                                    normalizeOriginRichText(inner));
                                i = closeIdx + 1;
                                continue;
                            }
                        }
                    }
                }
            }

            if (i + 2 < n && input[i + 2] == QLatin1Char('(')) {
                const int closeIdx = findMatchingParen(input, i + 2);
                if (closeIdx > i + 2) {
                    const QString inner = input.mid(i + 3, closeIdx - (i + 3));
                    if (code == QLatin1Char('g')) {
                        out += convertGreekInner(inner);
                        i = closeIdx + 1;
                        continue;
                    }
                    QString tag;
                    if (code == QLatin1Char('i'))
                        tag = QStringLiteral("i");
                    else if (code == QLatin1Char('b'))
                        tag = QStringLiteral("b");
                    else if (code == QLatin1Char('u'))
                        tag = QStringLiteral("u");
                    else if (code == QLatin1Char('-'))
                        tag = QStringLiteral("sub");
                    else if (code == QLatin1Char('+'))
                        tag = QStringLiteral("sup");
                    if (!tag.isEmpty()) {
                        out += QLatin1Char('<') + tag + QLatin1Char('>')
                                + normalizeOriginRichText(inner) + QStringLiteral("</") + tag
                                + QLatin1Char('>');
                        i = closeIdx + 1;
                        continue;
                    }
                }
            }
        }
        out.append(input[i]);
        ++i;
    }
    return out;
}

QString CanvasInlineTextEditor::htmlToOriginRichText(const QString &html)
{
    if (html.isEmpty() || !html.contains(QLatin1Char('<')))
        return html;

    QString out = html;
    // "\\b(a))" would end at the first ")": a tag around a single parenthesis, as in "<b>a)</b>",
    // stays as it is (normalizeOriginRichText() passes tags through).
    const auto fitsInParens = [](const QString &content) {
        return findMatchingParen(QLatin1Char('(') + content + QLatin1Char(')'), 0)
                == content.size() + 1;
    };
    auto replaceTagPair = [&](const QString &tag, const QString &escPrefix) {
        // Repeat from innermost outward to handle nested formatting tags cleanly.
        const QRegularExpression innerRx(
                QStringLiteral("<%1>((?:(?!</?%1>).)*)</%1>").arg(tag),
                QRegularExpression::CaseInsensitiveOption
                        | QRegularExpression::DotMatchesEverythingOption);
        int pos = 0;
        while (true) {
            const QRegularExpressionMatch m = innerRx.match(out, pos);
            if (!m.hasMatch())
                break;
            if (!fitsInParens(m.captured(1))) {
                pos = m.capturedEnd(0);
                continue;
            }
            out.replace(m.capturedStart(0), m.capturedLength(0),
                        escPrefix + QLatin1Char('(') + m.captured(1) + QLatin1Char(')'));
            pos = 0; // the tag around this one
        }
    };

    replaceTagPair(QStringLiteral("sup"), QStringLiteral("\\+"));
    replaceTagPair(QStringLiteral("sub"), QStringLiteral("\\-"));
    replaceTagPair(QStringLiteral("i"), QStringLiteral("\\i"));
    replaceTagPair(QStringLiteral("b"), QStringLiteral("\\b"));
    replaceTagPair(QStringLiteral("u"), QStringLiteral("\\u"));

    static const QRegularExpression fontRx(
            QStringLiteral("<font\\s+([^>]*)>((?:(?!</?font\\b).)*)</font>"),
            QRegularExpression::CaseInsensitiveOption
                    | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression faceAttrRx(
            QStringLiteral("face\\s*=\\s*[\"']([^\"']+)[\"']"),
            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression colorAttrRx(
            QStringLiteral("color\\s*=\\s*[\"']([^\"']+)[\"']"),
            QRegularExpression::CaseInsensitiveOption);
    int fontPos = 0;
    while (true) {
        const QRegularExpressionMatch m = fontRx.match(out, fontPos);
        if (!m.hasMatch())
            break;
        const QString attrs = m.captured(1);
        // "size" and other attributes have no escape: such a tag stays, too
        if (!fitsInParens(m.captured(2))
            || !QString(attrs).remove(faceAttrRx).remove(colorAttrRx).trimmed().isEmpty()) {
            fontPos = m.capturedEnd(0);
            continue;
        }
        QString repl = m.captured(2);
        const QRegularExpressionMatch fm = faceAttrRx.match(attrs);
        const QRegularExpressionMatch cm = colorAttrRx.match(attrs);
        if (cm.hasMatch())
            repl = QStringLiteral("\\c(%1)(%2)").arg(cm.captured(1), repl);
        if (fm.hasMatch())
            repl = QStringLiteral("\\f:%1(%2)").arg(fm.captured(1), repl);
        out.replace(m.capturedStart(0), m.capturedLength(0), repl);
        fontPos = 0;
    }

    return out;
}

QString CanvasInlineTextEditor::normalizeTypedRichText(const QString &input)
{
    return Graph::convertTypedScriptShorthand(normalizeOriginRichText(input));
}

namespace {
//! One replacement in a text field: [from, from + len) becomes repl, then [selFrom, selFrom +
//! selLen) is selected.
struct TagToggleEdit {
    int from = 0;
    int len = 0;
    QString repl;
    int selFrom = 0;
    int selLen = 0;
};

TagToggleEdit planTagToggle(const QString &text, int selStart, int selLen, const QString &openTag,
                            const QString &closeTag)
{
    const int ol = openTag.length();
    const int cl = closeTag.length();
    const QString sel = text.mid(selStart, selLen);
    auto isTagAt = [&text](int pos, const QString &tag) {
        return pos >= 0 && text.mid(pos, tag.length()).compare(tag, Qt::CaseInsensitive) == 0;
    };
    auto plainInside = [&](const QString &s) {
        return !s.contains(openTag, Qt::CaseInsensitive) && !s.contains(closeTag, Qt::CaseInsensitive);
    };
    TagToggleEdit e;
    if (selLen > 0) {
        // The selection is "<b>abc</b>": take the tags away.
        if (selLen >= ol + cl && sel.startsWith(openTag, Qt::CaseInsensitive)
            && sel.endsWith(closeTag, Qt::CaseInsensitive)) {
            const QString inner = sel.mid(ol, selLen - ol - cl);
            if (plainInside(inner)) {
                e = { selStart, selLen, inner, selStart, int(inner.length()) };
                return e;
            }
        }
        // The selection is "abc" inside "<b>abc</b>": take the tags around it away.
        if (isTagAt(selStart - ol, openTag) && isTagAt(selStart + selLen, closeTag)
            && plainInside(sel)) {
            e = { selStart - ol, selLen + ol + cl, sel, selStart - ol, selLen };
            return e;
        }
        e = { selStart, selLen, openTag + sel + closeTag, selStart + ol, selLen };
        return e;
    }
    // No selection, cursor in an empty "<b>|</b>": the second press takes the pair away.
    if (isTagAt(selStart - ol, openTag) && isTagAt(selStart, closeTag)) {
        e = { selStart - ol, ol + cl, QString(), selStart - ol, 0 };
        return e;
    }
    e = { selStart, 0, openTag + closeTag, selStart + ol, 0 };
    return e;
}
} // namespace

void CanvasInlineTextEditor::toggleTagInField(QLineEdit *le, const QString &openTag,
                                              const QString &closeTag)
{
    if (!le)
        return;
    const bool hasSel = le->hasSelectedText();
    const int start = hasSel ? le->selectionStart() : le->cursorPosition();
    const int len = hasSel ? le->selectedText().length() : 0;
    const TagToggleEdit e = planTagToggle(le->text(), start, len, openTag, closeTag);
    // insert() (not setText()) keeps the field's undo history: Ctrl+Z takes the change back.
    if (e.len > 0)
        le->setSelection(e.from, e.len);
    else
        le->setCursorPosition(e.from);
    le->insert(e.repl);
    if (e.selLen > 0)
        le->setSelection(e.selFrom, e.selLen);
    else
        le->setCursorPosition(e.selFrom);
}

void CanvasInlineTextEditor::toggleTagInField(QPlainTextEdit *te, const QString &openTag,
                                              const QString &closeTag)
{
    if (!te)
        return;
    QTextCursor cur = te->textCursor();
    const int start = cur.selectionStart();
    const int len = cur.selectionEnd() - start;
    // Cursor positions count one character per paragraph break, as toPlainText() does.
    const TagToggleEdit e = planTagToggle(te->toPlainText(), start, len, openTag, closeTag);
    cur.beginEditBlock();
    cur.setPosition(e.from);
    cur.setPosition(e.from + e.len, QTextCursor::KeepAnchor);
    cur.insertText(e.repl);
    cur.endEditBlock();
    cur.setPosition(e.selFrom);
    if (e.selLen > 0)
        cur.setPosition(e.selFrom + e.selLen, QTextCursor::KeepAnchor);
    te->setTextCursor(cur);
}

static Qt::WindowFlags inlineEditorWindowFlags()
{
    if (qApp && qApp->property("torigraph_automated_test").toBool())
        return Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint;
    return Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint;
}

CanvasInlineTextEditor::CanvasInlineTextEditor(Graph *graph, TargetKind kind, QWidget *parent)
    : QFrame(parent, inlineEditorWindowFlags()),
      d_graph(graph),
      d_kind(kind)
{
    setAttribute(Qt::WA_DeleteOnClose, true);
    setObjectName(QStringLiteral("CanvasInlineTextEditor"));
    setStyleSheet(QStringLiteral(
            "#CanvasInlineTextEditor {"
            "  background: #FFFFFF;"
            "  border: 1.5px solid #2563EB;"
            "  border-radius: 5px;"
            "}"
            "QToolButton {"
            "  font-family: 'Arial';"
            "  font-size: 9pt;"
            "  color: #1F2937;"
            "  background: #F3F4F6;"
            "  border: 1px solid #D1D5DB;"
            "  border-radius: 3px;"
            "  padding: 1px 5px;"
            "  min-height: 20px;"
            "}"
            "QToolButton:hover {"
            "  background: #E5E7EB;"
            "  border-color: #9CA3AF;"
            "}"
            "QLineEdit, QPlainTextEdit {"
            "  font-family: 'Arial';"
            "  font-size: 10pt;"
            "  color: #111827;"
            "  background: #FFFFFF;"
            "  border: 1px solid #CBD5E1;"
            "  border-radius: 3px;"
            "  padding: 2px 5px;"
            "  selection-background-color: #2563EB;"
            "  selection-color: #FFFFFF;"
            "}"));
}

CanvasInlineTextEditor *CanvasInlineTextEditor::openForAxisTitle(Graph *graph, int qwtAxisId,
                                                                 const QRect &anchorGlobalRect)
{
    if (!graph || qwtAxisId < 0 || qwtAxisId >= QwtPlot::axisCnt)
        return nullptr;
    QPointer<Graph> graphGuard(graph);
    if (s_active)
        s_active->close();
    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
        bar->hide();
    if (!graphGuard || !graphGuard->plotWidget())
        return nullptr;

    CanvasInlineTextEditor *ed =
            new CanvasInlineTextEditor(graphGuard.data(), TargetKind::AxisTitle, graphGuard->window());
    ed->d_qwt_axis = qwtAxisId;
    ed->d_initial_stored_text = graphGuard->axisTitle(qwtAxisId);
    ed->d_initial_clean_text = htmlToOriginRichText(ed->d_initial_stored_text);
    ed->buildUi(false, ed->d_initial_clean_text);
    s_active = ed;
    ed->popupNearRect(anchorGlobalRect);
    return ed;
}

CanvasInlineTextEditor *CanvasInlineTextEditor::openForPlotTitle(Graph *graph,
                                                                 const QRect &anchorGlobalRect)
{
    if (!graph || !graph->plotWidget())
        return nullptr;
    QPointer<Graph> graphGuard(graph);
    if (s_active)
        s_active->close();
    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
        bar->hide();
    if (!graphGuard || !graphGuard->plotWidget())
        return nullptr;

    CanvasInlineTextEditor *ed =
            new CanvasInlineTextEditor(graphGuard.data(), TargetKind::PlotTitle, graphGuard->window());
    ed->d_initial_stored_text = graphGuard->plotWidget()->title().text();
    ed->d_initial_clean_text = htmlToOriginRichText(ed->d_initial_stored_text);
    ed->buildUi(false, ed->d_initial_clean_text);
    s_active = ed;
    ed->popupNearRect(anchorGlobalRect);
    return ed;
}

CanvasInlineTextEditor *CanvasInlineTextEditor::openForLegendOrText(Graph *graph, long markerKey,
                                                                    int legendLineIndex,
                                                                    const QRect &anchorGlobalRect)
{
    if (!graph || !graph->plotWidget())
        return nullptr;
    QPointer<Graph> graphGuard(graph);
    if (s_active)
        s_active->close();
    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
        bar->hide();
    if (!graphGuard || !graphGuard->plotWidget())
        return nullptr;
    Legend *leg = dynamic_cast<Legend *>(graphGuard->plotWidget()->marker(markerKey));
    if (!leg)
        return nullptr;

    const bool isMainLegend = (graphGuard->legend() == leg);
    const TargetKind kind = isMainLegend ? TargetKind::LegendItem : TargetKind::TextAnnotation;
    CanvasInlineTextEditor *ed =
            new CanvasInlineTextEditor(graphGuard.data(), kind, graphGuard->window());
    ed->d_marker_key = markerKey;

    if (isMainLegend) {
        const QStringList lines = splitLegendLinesPreservingEmpty(leg->text());
        const int idx = (legendLineIndex >= 0 && legendLineIndex < lines.size()) ? legendLineIndex
                                                                                 : 0;
        ed->d_legend_line_index = idx;
        const QString rawLine = (idx < lines.size()) ? lines[idx] : QString();
        splitLegendRowToken(graph, rawLine, ed->d_preserved_prefix, ed->d_initial_stored_text,
                            ed->d_had_placeholder, ed->d_original_placeholder_tail);
        ed->d_initial_clean_text = htmlToOriginRichText(ed->d_initial_stored_text);
        ed->buildUi(false, ed->d_initial_clean_text);
    } else {
        ed->d_legend_line_index = -1;
        ed->d_initial_stored_text = leg->text();
        ed->d_initial_clean_text = htmlToOriginRichText(ed->d_initial_stored_text);
        const bool multiLine = true;
        ed->buildUi(multiLine, ed->d_initial_clean_text);
    }

    s_active = ed;
    ed->popupNearRect(anchorGlobalRect);
    return ed;
}

void CanvasInlineTextEditor::buildUi(bool multiLine, const QString &initialText)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 5, 6, 6);
    root->setSpacing(4);

    QHBoxLayout *strip = new QHBoxLayout();
    strip->setContentsMargins(0, 0, 0, 0);
    strip->setSpacing(3);

    auto makeBtn = [this](const QString &label, const QString &tip, bool bold = false,
                          bool italic = false) -> QToolButton * {
        QToolButton *b = new QToolButton(this);
        b->setText(label);
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        QFont f(QStringLiteral("Arial"), 9);
        f.setBold(bold);
        f.setItalic(italic);
        b->setFont(f);
        return b;
    };

    QToolButton *btnItalic = makeBtn(QStringLiteral("I"), tr("Italic (Ctrl+I)"), false, true);
    d_format_buttons.insert(QStringLiteral("<i>"), btnItalic);
    connect(btnItalic, &QToolButton::clicked, this,
            [this]() { wrapSelection(QStringLiteral("<i>"), QStringLiteral("</i>")); });
    strip->addWidget(btnItalic);

    QToolButton *btnBold = makeBtn(QStringLiteral("B"), tr("Bold (Ctrl+B)"), true, false);
    d_format_buttons.insert(QStringLiteral("<b>"), btnBold);
    connect(btnBold, &QToolButton::clicked, this,
            [this]() { wrapSelection(QStringLiteral("<b>"), QStringLiteral("</b>")); });
    strip->addWidget(btnBold);

    QToolButton *btnSub = makeBtn(QStringLiteral("X\u2082"), tr("Subscript"));
    btnSub->setObjectName(QStringLiteral("InlineSubscriptButton"));
    d_format_buttons.insert(QStringLiteral("<sub>"), btnSub);
    connect(btnSub, &QToolButton::clicked, this,
            [this]() { wrapSelection(QStringLiteral("<sub>"), QStringLiteral("</sub>")); });
    strip->addWidget(btnSub);

    QToolButton *btnSup = makeBtn(QStringLiteral("X\u00B2"), tr("Superscript"));
    btnSup->setObjectName(QStringLiteral("InlineSuperscriptButton"));
    d_format_buttons.insert(QStringLiteral("<sup>"), btnSup);
    connect(btnSup, &QToolButton::clicked, this,
            [this]() { wrapSelection(QStringLiteral("<sup>"), QStringLiteral("</sup>")); });
    strip->addWidget(btnSup);

    strip->addSpacing(3);

    const QStringList greekSymbols = { QStringLiteral("\u03B5"), QStringLiteral("\u03C3"),
                                       QStringLiteral("\u03BC"), QStringLiteral("\u0394"),
                                       QStringLiteral("\u03B8"), QStringLiteral("\u00B0"),
                                       QStringLiteral("\u00B1") };
    for (const QString &sym : greekSymbols) {
        QToolButton *gb = makeBtn(sym, tr("Insert %1").arg(sym));
        connect(gb, &QToolButton::clicked, this, [this, sym]() { insertSnippet(sym); });
        strip->addWidget(gb);
    }

    // Audit item 23: the rest of the symbols the inspector offers (α λ ρ Å × ...) in a menu.
    QToolButton *btnGreek =
            makeBtn(QStringLiteral("αβ ▾"), tr("Insert Greek Symbol"));
    btnGreek->setObjectName(QStringLiteral("InlineGreekButton"));
    btnGreek->setPopupMode(QToolButton::InstantPopup);
    QMenu *greekMenu = new QMenu(btnGreek);
    greekMenu->setObjectName(QStringLiteral("InlineGreekMenu"));
    greekMenu->setFont(QFont(QStringLiteral("Arial"), 9));
    const QList<QPair<QString, QString>> greekItems = {
        { tr("\xCE\xB1 (alpha)"), QStringLiteral("α") },
        { tr("\xCE\xB2 (beta)"), QStringLiteral("β") },
        { tr("\xCE\xB3 (gamma)"), QStringLiteral("γ") },
        { tr("\xCE\xB4 (delta)"), QStringLiteral("δ") },
        { tr("\xCE\x94 (Delta)"), QStringLiteral("Δ") },
        { tr("\xCE\xB5 (epsilon)"), QStringLiteral("ε") },
        { tr("\xCE\xB8 (theta)"), QStringLiteral("θ") },
        { tr("\xCE\xBB (lambda)"), QStringLiteral("λ") },
        { tr("\xCE\xBC (mu)"), QStringLiteral("μ") },
        { tr("\xCF\x81 (rho)"), QStringLiteral("ρ") },
        { tr("\xCF\x83 (sigma)"), QStringLiteral("σ") },
        { tr("\xCF\x84 (tau)"), QStringLiteral("τ") },
        { tr("\xCF\x86 (phi)"), QStringLiteral("φ") },
        { tr("\xCE\xA9 (Omega)"), QStringLiteral("Ω") },
        { tr("\xC3\x85 (Angstrom)"), QStringLiteral("Å") },
        { tr("\xC3\x97 (times)"), QStringLiteral("×") },
    };
    for (const auto &pair : greekItems) {
        QAction *act = greekMenu->addAction(pair.first);
        act->setData(pair.second);
        const QString snippet = pair.second;
        connect(act, &QAction::triggered, this, [this, snippet]() { insertSnippet(snippet); });
    }
    btnGreek->setMenu(greekMenu);
    strip->addWidget(btnGreek);

    strip->addSpacing(3);

    QToolButton *btnUnits =
            makeBtn(tr("Unit") + QStringLiteral(" \u25BE"), tr("Insert Common Unit"));
    btnUnits->setPopupMode(QToolButton::InstantPopup);
    QMenu *unitMenu = new QMenu(btnUnits);
    unitMenu->setFont(QFont(QStringLiteral("Arial"), 9));
    const QList<QPair<QString, QString>> unitItems = {
        { QStringLiteral("MPa"), QStringLiteral("MPa") },
        { QStringLiteral("GPa"), QStringLiteral("GPa") },
        { QStringLiteral("wt.%"), QStringLiteral("wt.%") },
        { QStringLiteral("at.%"), QStringLiteral("at.%") },
        { QStringLiteral("mass ppm"), QStringLiteral("mass ppm") },
        { QStringLiteral("K"), QStringLiteral("K") },
        { QStringLiteral("\u00B0C"), QStringLiteral("\u00B0C") },
        { QStringLiteral("s\u207B\u00B9"), QStringLiteral("s<sup>-1</sup>") },
        { QStringLiteral("mm\u207B\u00B3"), QStringLiteral("mm<sup>-3</sup>") },
        { QStringLiteral("\u03BCm"), QStringLiteral("\u03BCm") },
        { QStringLiteral("nm"), QStringLiteral("nm") }
    };
    for (const auto &pair : unitItems) {
        QAction *act = unitMenu->addAction(pair.first);
        const QString snippet = pair.second;
        connect(act, &QAction::triggered, this, [this, snippet]() { insertSnippet(snippet); });
    }
    btnUnits->setMenu(unitMenu);
    strip->addWidget(btnUnits);

    strip->addStretch(1);

    QToolButton *btnDetails = makeBtn(tr("Details..."), tr("Open Full Properties Dialog"));
    connect(btnDetails, &QToolButton::clicked, this,
            &CanvasInlineTextEditor::openLegacyDetailsDialog);
    strip->addWidget(btnDetails);

    root->addLayout(strip);

    if (multiLine) {
        d_text_edit = new QPlainTextEdit(this);
        d_text_edit->setFont(QFont(QStringLiteral("Arial"), 10));
        d_text_edit->setPlainText(initialText);
        d_text_edit->setFixedHeight(64);
        d_text_edit->setMinimumWidth(340);
        d_text_edit->selectAll();
        d_text_edit->installEventFilter(this);
        connect(d_text_edit, &QPlainTextEdit::textChanged, this,
                &CanvasInlineTextEditor::updateRichPreview);
        root->addWidget(d_text_edit);
    } else {
        d_line_edit = new QLineEdit(this);
        d_line_edit->setFont(QFont(QStringLiteral("Arial"), 10));
        d_line_edit->setText(initialText);
        d_line_edit->setMinimumWidth(340);
        d_line_edit->selectAll();
        d_line_edit->installEventFilter(this);
        connect(d_line_edit, &QLineEdit::textChanged, this,
                &CanvasInlineTextEditor::updateRichPreview);
        connect(d_line_edit, &QLineEdit::returnPressed, this, [this]() {
            commitIfNeeded();
            close();
        });
        root->addWidget(d_line_edit);
    }

    d_preview_label = new QLabel(this);
    d_preview_label->setTextFormat(Qt::RichText);
    d_preview_label->setWordWrap(true);
    d_preview_label->setMinimumWidth(340);
    d_preview_label->setStyleSheet(QStringLiteral(
            "QLabel { font-family: 'Arial'; font-size: 9pt; color: #374151;"
            " background: #F8FAFC; border: 1px solid #E2E8F0; border-radius: 3px;"
            " padding: 3px 6px; }"));
    d_preview_label->hide();
    root->addWidget(d_preview_label);

    // The keys are the same in every inline editor; say so under the field.
    d_key_hint = new QLabel(this);
    d_key_hint->setObjectName(QStringLiteral("InlineEditorKeyHint"));
    d_key_hint->setTextFormat(Qt::PlainText);
    d_key_hint->setStyleSheet(QStringLiteral(
            "QLabel { font-size: 8.5pt; color: #64748B; background: transparent; padding: 0 2px; }"));
    d_key_hint->setText(keyHintText());
    root->addWidget(d_key_hint);
    // Audit item 25: the shorthand works in every text, not only in axis titles.
    d_markup_hint = new QLabel(this);
    d_markup_hint->setObjectName(QStringLiteral("InlineEditorMarkupHint"));
    d_markup_hint->setTextFormat(Qt::PlainText);
    d_markup_hint->setStyleSheet(d_key_hint->styleSheet());
    d_markup_hint->setText(tr("m^2: superscript / T_m: subscript"));
    root->addWidget(d_markup_hint);
    updateRichPreview();
}

QString CanvasInlineTextEditor::keyHintText() const
{
    if (d_text_edit)
        return tr("Enter: confirm / Shift+Enter: new line / Esc: cancel");
    return tr("Enter: confirm / Esc: cancel");
}

CanvasInlineTextEditor *CanvasInlineTextEditor::activeEditor()
{
    return s_active.data();
}

void CanvasInlineTextEditor::setNewTextAnnotation(const QString &beforeSnapshot)
{
    if (d_kind != TargetKind::TextAnnotation)
        return;
    d_new_text = true;
    d_new_text_before = beforeSnapshot;
}

void CanvasInlineTextEditor::emphasizeFormatButton(const QString &openTag)
{
    QToolButton *btn = d_format_buttons.value(openTag, nullptr);
    if (!btn)
        return;
    btn->setStyleSheet(QStringLiteral(
            "QToolButton { background: #DBEAFE; border: 1.5px solid #2563EB; color: #1E3A8A; }"));
    if (d_key_hint)
        d_key_hint->setText(tr("Select the characters to format, then press %1").arg(btn->text())
                            + QStringLiteral("  |  ") + keyHintText());
    adjustSize();
}

void CanvasInlineTextEditor::removeNewTextAnnotation()
{
    // The text was placed only a moment ago and nothing was typed: take it away again, so a
    // cancelled placement leaves the page as it was (and no Undo step).
    Graph *g = d_graph.data();
    if (!g || !g->plotWidget() || d_marker_key < 0)
        return;
    if (!dynamic_cast<Legend *>(g->plotWidget()->marker(d_marker_key)))
        return;
    // Select the text without a move/resize frame: removing it from such a frame clears
    // the selection before the text itself is removed.
    g->deselectMarker();
    g->setCurrentSelection(
            { Graph::GraphSelection::TextAnnotation, static_cast<int>(d_marker_key), -1 });
    if (g->selectedMarkerKey() != d_marker_key)
        g->setSelectedMarker(d_marker_key, false);
    g->removeMarker();
    g->deselect();
    g->replot();
}

void CanvasInlineTextEditor::popupNearRect(const QRect &anchorGlobalRect)
{
    ensurePolished();
    adjustSize();
    const QSize sz = sizeHint().expandedTo(QSize(356, height()));
    resize(sz);

    QScreen *scr = QGuiApplication::screenAt(anchorGlobalRect.center());
    if (!scr && d_graph)
        scr = d_graph->screen();
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    const QRect avail = scr ? scr->availableGeometry().adjusted(4, 4, -4, -4)
                            : QRect(0, 0, 1920, 1080);

    ToriUx::PopupAnchorSide pref = ToriUx::PopupAnchorSide::Above;
    if (d_kind == TargetKind::AxisTitle) {
        switch (d_qwt_axis) {
        case QwtPlot::xBottom:
            pref = ToriUx::PopupAnchorSide::Below;
            break;
        case QwtPlot::yLeft:
            pref = ToriUx::PopupAnchorSide::Left;
            break;
        case QwtPlot::yRight:
            pref = ToriUx::PopupAnchorSide::Right;
            break;
        default:
            pref = ToriUx::PopupAnchorSide::Above;
            break;
        }
    } else if (d_kind == TargetKind::LegendItem || d_kind == TargetKind::TextAnnotation) {
        pref = ToriUx::PopupAnchorSide::Nearest;
    }

    const QRect canvasAvoid = ToriUx::graphCanvasRectGlobal(d_graph);
    const QPoint pt = ToriUx::placeRectOutsideAvoid(
            sz, anchorGlobalRect.center(), canvasAvoid, anchorGlobalRect, avail, pref, QRect(), 6);

    move(pt);
    show();
    raise();
    activateWindow();
    if (d_line_edit)
        d_line_edit->setFocus(Qt::PopupFocusReason);
    else if (d_text_edit)
        d_text_edit->setFocus(Qt::PopupFocusReason);
}

static bool hasRichTextMarkupInline(const QString &raw)
{
    static const QRegularExpression rxHtml(
            QStringLiteral("</?(?:i|b|u|sub|sup|font\\b[^>]*)>"),
            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rxOrigin(
            QStringLiteral("\\\\(?:[ibug\\-\\+]\\(|f:[^()]+\\(|c(?:\\d+|\\([^()]+\\))\\()"));
    return raw.contains(rxHtml) || raw.contains(rxOrigin)
            || CanvasInlineTextEditor::normalizeTypedRichText(raw) != raw;
}

void CanvasInlineTextEditor::updateRichPreview()
{
    if (!d_preview_label)
        return;
    const QString raw = currentEditorText();
    if (raw.trimmed().isEmpty() || !hasRichTextMarkupInline(raw)) {
        if (!d_preview_label->isHidden()) {
            d_preview_label->hide();
            adjustSize();
        }
        return;
    }
    QString esc = normalizeTypedRichText(raw).toHtmlEscaped();
    static const QRegularExpression rxAllowed(
            QStringLiteral("&lt;(/?(?:i|b|u|sub|sup)|/font|font\\s+(?:face|color)=&quot;[^&]+&quot;)&gt;"),
            QRegularExpression::CaseInsensitiveOption);
    esc.replace(rxAllowed, QStringLiteral("<\\1>"));
    esc.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    esc.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
    d_preview_label->setText(esc);
    if (d_preview_label->isHidden()) {
        d_preview_label->show();
        adjustSize();
    }
}

QString CanvasInlineTextEditor::currentEditorText() const
{
    if (d_line_edit)
        return d_line_edit->text();
    if (d_text_edit)
        return d_text_edit->toPlainText();
    return QString();
}

void CanvasInlineTextEditor::wrapSelection(const QString &openTag, const QString &closeTag)
{
    // A second press on the same characters takes the format away again (audit item 22).
    if (d_line_edit) {
        toggleTagInField(d_line_edit, openTag, closeTag);
        d_line_edit->setFocus();
    } else if (d_text_edit) {
        toggleTagInField(d_text_edit, openTag, closeTag);
        d_text_edit->setFocus();
    }
}

void CanvasInlineTextEditor::insertSnippet(const QString &snippet)
{
    if (d_line_edit) {
        d_line_edit->insert(snippet);
        d_line_edit->setFocus();
    } else if (d_text_edit) {
        d_text_edit->insertPlainText(snippet);
        d_text_edit->setFocus();
    }
}

bool CanvasInlineTextEditor::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == d_line_edit || watched == d_text_edit) && event->type() == QEvent::KeyPress) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Escape) {
            cancelAndClose();
            return true;
        }
        if (watched == d_text_edit
            && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
            && !(ke->modifiers() & Qt::ShiftModifier)) {
            commitIfNeeded();
            close();
            return true;
        }
        if (ke->modifiers() == Qt::ControlModifier) {
            if (ke->key() == Qt::Key_I) {
                wrapSelection(QStringLiteral("<i>"), QStringLiteral("</i>"));
                return true;
            }
            if (ke->key() == Qt::Key_B) {
                wrapSelection(QStringLiteral("<b>"), QStringLiteral("</b>"));
                return true;
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

void CanvasInlineTextEditor::closeEvent(QCloseEvent *event)
{
    if (!d_finished)
        commitIfNeeded();
    if (s_active == this)
        s_active = nullptr;
    QFrame::closeEvent(event);
}

void CanvasInlineTextEditor::cancelActiveForMultiLayer(MultiLayer *ml)
{
    if (!ml || !s_active)
        return;
    Graph *g = s_active->d_graph.data();
    if (!g || g->multiLayerParent() == ml)
        s_active->cancelAndClose();
}

void CanvasInlineTextEditor::cancelActiveForGraph(Graph *g)
{
    if (!g || !s_active)
        return;
    if (s_active->d_graph.data() == g)
        s_active->cancelAndClose();
}

void CanvasInlineTextEditor::discardActiveForGraph(Graph *g)
{
    if (!g || !s_active || s_active->d_graph.data() != g)
        return;
    s_active->d_finished = true; // nothing is written to or removed from the dying graph
    s_active->close();
}

void CanvasInlineTextEditor::cancelAndClose()
{
    const bool removeNew = d_new_text && !d_finished;
    d_finished = true;
    if (removeNew)
        removeNewTextAnnotation();
    close();
}

void CanvasInlineTextEditor::commitIfNeeded()
{
    if (d_finished)
        return;
    d_finished = true;

    Graph *g = d_graph.data();
    if (!g || !g->plotWidget())
        return;

    MultiLayer *ml = g->multiLayerParent();
    if (!ml)
        return;

    const QString rawEdited = currentEditorText();
    // "Unchanged" is judged on what was typed, so a text that already holds a literal ^ or _
    // is left alone when it is only opened and closed; a confirmed edit gets the same
    // m^2 / T_m conversion as axis titles (audit item 25).
    const bool unchanged = (rawEdited == d_initial_clean_text);
    const QString normalized =
            unchanged ? d_initial_stored_text : normalizeTypedRichText(rawEdited);
    if (d_new_text && unchanged) {
        if (d_keep_new_text) {
            // Details... on a text placed just now: keep it as one "add" step.
            if (!d_new_text_before.isEmpty())
                ml->pushUndoSnapshot(tr("Add Text Annotation"), d_new_text_before);
        } else {
            removeNewTextAnnotation();
        }
        return;
    }
    if (d_new_text && normalized.trimmed().isEmpty() && !d_keep_new_text) {
        removeNewTextAnnotation();
        return;
    }
    if (unchanged)
        return;

    const QString beforeSnap = d_new_text ? d_new_text_before : ml->captureUndoSnapshot();

    switch (d_kind) {
    case TargetKind::AxisTitle: {
        if (d_qwt_axis >= 0 && d_qwt_axis < QwtPlot::axisCnt) {
            QFont af = g->axisTitleFont(d_qwt_axis);
            if (af.family().trimmed().isEmpty()) {
                af.setFamily(QStringLiteral("Arial"));
                g->setAxisTitleFont(d_qwt_axis, af);
            }
            g->setAxisTitleAuto(d_qwt_axis, false);
            g->setAxisTitle(d_qwt_axis, normalized);
            if (ml && !beforeSnap.isEmpty())
                ml->pushUndoSnapshot(tr("Edit Axis Title"), beforeSnap);
        }
        break;
    }
    case TargetKind::PlotTitle: {
        QwtText t = g->plotWidget()->title();
        QFont tf = t.font();
        if (tf.family().trimmed().isEmpty())
            tf = QFont(QStringLiteral("Arial"), 14, QFont::Bold, false);
        t.setFont(tf);
        t.setText(normalized);
        g->plotWidget()->setTitle(t);
        g->replot();
        emit g->modifiedGraph();
        if (ml && !beforeSnap.isEmpty())
            ml->pushUndoSnapshot(tr("Edit Plot Title"), beforeSnap);
        break;
    }
    case TargetKind::LegendItem: {
        Legend *leg = dynamic_cast<Legend *>(g->plotWidget()->marker(d_marker_key));
        if (!leg)
            break;
        QFont lf = leg->font();
        if (lf.family().trimmed().isEmpty()) {
            lf.setFamily(QStringLiteral("Arial"));
            leg->setFont(lf);
        }
        QStringList lines = splitLegendLinesPreservingEmpty(leg->text());
        if (d_legend_line_index >= 0 && d_legend_line_index < lines.size()) {
            if (d_had_placeholder && normalized == d_initial_stored_text)
                lines[d_legend_line_index] = d_preserved_prefix + d_original_placeholder_tail;
            else
                lines[d_legend_line_index] = d_preserved_prefix + normalized;
            leg->setText(lines.join(QStringLiteral("\n")));
            g->replot();
            emit g->modifiedGraph();
            if (ml && !beforeSnap.isEmpty())
                ml->pushUndoSnapshot(tr("Edit Legend Text"), beforeSnap);
        }
        break;
    }
    case TargetKind::TextAnnotation: {
        Legend *leg = dynamic_cast<Legend *>(g->plotWidget()->marker(d_marker_key));
        if (!leg)
            break;
        QFont lf = leg->font();
        if (lf.family().trimmed().isEmpty()) {
            lf.setFamily(QStringLiteral("Arial"));
            leg->setFont(lf);
        }
        leg->setText(normalized);
        g->replot();
        emit g->modifiedGraph();
        if (ml && !beforeSnap.isEmpty())
            ml->pushUndoSnapshot(d_new_text ? tr("Add Text Annotation")
                                            : tr("Edit Text Annotation"),
                                 beforeSnap);
        break;
    }
    }
}

void CanvasInlineTextEditor::openLegacyDetailsDialog()
{
    // A text placed just now stays when its details dialog is opened.
    d_keep_new_text = true;
    commitIfNeeded();
    const QPointer<Graph> graphGuard = d_graph;
    const TargetKind kind = d_kind;
    const int qwtAxis = d_qwt_axis;
    const long markerKey = d_marker_key;
    close();

    QTimer::singleShot(0, [graphGuard, kind, qwtAxis, markerKey]() {
        Graph *g = graphGuard.data();
        if (!g)
            return;
        switch (kind) {
        case TargetKind::PlotTitle:
            emit g->viewTitleDialog();
            break;
        case TargetKind::AxisTitle:
            if (qwtAxis == QwtPlot::xBottom)
                emit g->xAxisTitleDblClicked();
            else if (qwtAxis == QwtPlot::yLeft)
                emit g->yAxisTitleDblClicked();
            else if (qwtAxis == QwtPlot::yRight)
                emit g->rightAxisTitleDblClicked();
            else if (qwtAxis == QwtPlot::xTop)
                emit g->topAxisTitleDblClicked();
            break;
        case TargetKind::LegendItem:
        case TargetKind::TextAnnotation:
            if (markerKey >= 0)
                g->setSelectedMarker(markerKey, false);
            emit g->viewTextDialog();
            break;
        }
    });
}
