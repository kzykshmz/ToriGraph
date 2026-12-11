/***************************************************************************
    File                 : ole_test_suites_180.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 180: Japanese text of an Arial
                           graph keeps its characters in a PDF export (R8X-03).
 ***************************************************************************/

// R8X-03: kana / kanji in an Arial graph were drawn with the Windows fallback (Yu Gothic UI).
// Its glyphs of 日 and 力 are shared with the Kangxi radicals ⽇ U+2F47 and ⼒ U+2F12, and the
// ToUnicode map Qt writes into a PDF takes the lowest code point of a glyph, so "応力" and
// "日本語" could not be found in the PDF and copied as other characters (SVG / EMF were right).
// BIZ UDPGothic (the Japanese face decided for ToriGraph) has its own glyphs for the radicals,
// so it is now registered as the substitute of the Latin graph faces at startup.
//
// 180a With BIZ UDPGothic installed, Arial / Times New Roman list it as their substitute;
//      Japanese text in an Arial font is measured with BIZ UDPGothic advances while Latin text
//      keeps the Arial advances. Without BIZ UDPGothic nothing is registered (skipped with a
//      note).
// 180b A graph whose title and axis titles mix Japanese and Latin text (Arial and Times New
//      Roman) is exported to PDF; the ToUnicode CMaps (inflated with qUncompress) hold U+65E5 日,
//      U+529B 力, U+5FDC 応 and U+8A9E 語 and neither U+2F47 nor U+2F12, and the Latin letters
//      stay in an Arial subset font.

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "ModernUiTheme.h"
#include "MultiLayer.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QFont>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QRegularExpression>
#include <QSet>
#include <QDir>

#include <iostream>

namespace {

int g180Failures = 0;

#define CHECK180(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g180Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppWinGuard180
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard180(ApplicationWindow *w) : win(w)
    {
        win->setHeadlessMode(true);
        win->applyUserSettings();
        win->confirmCloseTable = false;
        win->confirmCloseMatrix = false;
        win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = false;
        win->confirmCloseFolder = false;
        win->confirmCloseNotes = false;
    }
    ~AppWinGuard180()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }
    ApplicationWindow *operator->() const { return win; }
};

// Inflates a FlateDecode stream (zlib format) with qUncompress, which wants the expected size
// as a 4-byte big-endian prefix (it grows the buffer when the guess is too small).
QByteArray inflate180(const QByteArray &zdata)
{
    if (zdata.size() < 2 || static_cast<unsigned char>(zdata.at(0)) != 0x78)
        return QByteArray();
    const quint32 guess = static_cast<quint32>(qMin(zdata.size() * 8, 64 * 1024 * 1024));
    QByteArray in;
    in.reserve(zdata.size() + 4);
    in.append(char((guess >> 24) & 0xff));
    in.append(char((guess >> 16) & 0xff));
    in.append(char((guess >> 8) & 0xff));
    in.append(char(guess & 0xff));
    in.append(zdata);
    return qUncompress(in);
}

// Every stream of the PDF, inflated when it is FlateDecode.
QList<QByteArray> pdfStreams180(const QByteArray &pdf)
{
    QList<QByteArray> out;
    int pos = 0;
    while (true) {
        int s = pdf.indexOf("stream", pos);
        if (s < 0)
            break;
        // skip "endstream"
        if (s >= 3 && pdf.mid(s - 3, 3) == "end") {
            pos = s + 6;
            continue;
        }
        int dataStart = s + 6;
        if (dataStart < pdf.size() && pdf.at(dataStart) == '\r')
            ++dataStart;
        if (dataStart < pdf.size() && pdf.at(dataStart) == '\n')
            ++dataStart;
        const int e = pdf.indexOf("endstream", dataStart);
        if (e < 0)
            break;
        const int dictStart = pdf.lastIndexOf("<<", s);
        const QByteArray dict = dictStart >= 0 ? pdf.mid(dictStart, s - dictStart) : QByteArray();
        QByteArray data = pdf.mid(dataStart, e - dataStart);
        if (dict.contains("/FlateDecode")) {
            if (dict.contains("/Image"))
                data.clear();
            else
                data = inflate180(data);
        }
        out.append(data);
        pos = e + 9;
    }
    return out;
}

// Unicode code points named as destinations in a ToUnicode CMap (bfchar and bfrange).
QSet<uint> cmapCodePoints180(const QByteArray &cmap)
{
    QSet<uint> cps;
    auto addUtf16Hex = [&cps](const QByteArray &hex, uint offset) {
        QVector<ushort> units;
        for (int i = 0; i + 4 <= hex.size(); i += 4)
            units.append(static_cast<ushort>(hex.mid(i, 4).toUInt(nullptr, 16)));
        if (units.isEmpty())
            return;
        units.last() = static_cast<ushort>(units.last() + offset);
        const QString s = QString::fromUtf16(units.constData(), units.size());
        for (uint cp : s.toUcs4())
            cps.insert(cp);
    };
    const QRegularExpression section(QStringLiteral("begin(bfchar|bfrange)(.*?)end\\1"),
                                     QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpression token(QStringLiteral("<([0-9A-Fa-f]*)>|\\[|\\]"));
    const QString text = QString::fromLatin1(cmap.constData(), cmap.size());
    auto it = section.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        const bool range = m.captured(1) == QLatin1String("bfrange");
        QStringList toks;
        auto ti = token.globalMatch(m.captured(2));
        while (ti.hasNext()) {
            const auto t = ti.next();
            toks.append(t.captured(0).startsWith(QLatin1Char('<')) ? t.captured(1) : t.captured(0));
        }
        int i = 0;
        while (i < toks.size()) {
            if (!range) {
                if (i + 1 < toks.size())
                    addUtf16Hex(toks.at(i + 1).toLatin1(), 0);
                i += 2;
                continue;
            }
            if (i + 2 >= toks.size())
                break;
            const uint lo = toks.at(i).toUInt(nullptr, 16);
            const uint hi = toks.at(i + 1).toUInt(nullptr, 16);
            if (toks.at(i + 2) == QLatin1String("[")) {
                i += 3;
                while (i < toks.size() && toks.at(i) != QLatin1String("]"))
                    addUtf16Hex(toks.at(i++).toLatin1(), 0);
                ++i;
            } else {
                for (uint c = lo; c <= hi && c - lo < 0x10000; ++c)
                    addUtf16Hex(toks.at(i + 2).toLatin1(), c - lo);
                i += 3;
            }
        }
    }
    return cps;
}

QString hexCp180(uint cp)
{
    return QStringLiteral("U+") + QString::number(cp, 16).toUpper().rightJustified(4, QLatin1Char('0'));
}

} // namespace

int runSuite180JapaneseGraphTextInPdf(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 180: Japanese graph text in PDF exports (R8X-03) ===\n";
    g180Failures = 0;

    const QString biz = ModernUiTheme::japaneseUiFamily();
    const QString jaText = QString::fromUtf8("応力と日本語");
    const QString latinText = QStringLiteral("Stress (MPa) Strain");

    // ---------------- 180a: substitutes ----------------
    if (biz.isEmpty()) {
        std::cout << "[INFO] 180: BIZ UDPGothic is not installed; checking that nothing is "
                     "registered and skipping the PDF checks\n";
        CHECK180(ModernUiTheme::installJapaneseGraphFontSubstitutes().isEmpty(),
                 "180a: substitutes registered without BIZ UDPGothic");
        std::cout << "[PASS] Suite 180 (skipped: no BIZ UDPGothic)\n";
        return 0;
    }
    for (const QString &fam : { QStringLiteral("Arial"), QStringLiteral("Times New Roman") }) {
        CHECK180(QFont::substitutes(fam).contains(biz, Qt::CaseInsensitive),
                 "180a: " << fam.toStdString() << " has no BIZ UDPGothic substitute: '"
                          << QFont::substitutes(fam).join(QLatin1Char(',')).toStdString() << "'");
    }
    {
        QFont arial(QStringLiteral("Arial"));
        arial.setPixelSize(40);
        QFont bizOnly(biz);
        bizOnly.setPixelSize(40);
        const qreal jaArial = QFontMetricsF(arial).horizontalAdvance(jaText);
        const qreal jaBiz = QFontMetricsF(bizOnly).horizontalAdvance(jaText);
        const qreal laArial = QFontMetricsF(arial).horizontalAdvance(latinText);
        const qreal laBiz = QFontMetricsF(bizOnly).horizontalAdvance(latinText);
        std::cout << "[INFO] 180a: 40 px '" << jaText.toStdString() << "' Arial " << jaArial
                  << " / BIZ UDPGothic " << jaBiz << "; '" << latinText.toStdString()
                  << "' Arial " << laArial << " / BIZ UDPGothic " << laBiz << "\n";
        CHECK180(qAbs(jaArial - jaBiz) < 0.5,
                 "180a: Japanese text of an Arial font not measured with BIZ UDPGothic: "
                         << jaArial << " vs " << jaBiz);
        CHECK180(qAbs(laArial - laBiz) > 1.0,
                 "180a: Latin text of an Arial font measured like BIZ UDPGothic: " << laArial);
        CHECK180(QFontInfo(arial).family().compare(QLatin1String("Arial"), Qt::CaseInsensitive) == 0,
                 "180a: Arial resolves to " << QFontInfo(arial).family().toStdString());
    }

    // ---------------- 180b: PDF export ----------------
    {
        AppWinGuard180 app(new ApplicationWindow());
        MultiLayer *ml = app->newGraph(QStringLiteral("G180"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK180(g != nullptr, "180b: graph");
        if (g) {
            g->setTitle(QString::fromUtf8("応力と日本語 Stress"));
            g->setTitleFont(QFont(QStringLiteral("Arial"), 18));
            g->setAxisTitle(QwtPlot::xBottom, QString::fromUtf8("ひずみ Strain (%)"));
            g->setAxisTitleFont(QwtPlot::xBottom, QFont(QStringLiteral("Arial"), 16));
            g->setAxisTitle(QwtPlot::yLeft, QString::fromUtf8("応力 Stress (MPa)"));
            g->setAxisTitleFont(QwtPlot::yLeft, QFont(QStringLiteral("Times New Roman"), 16));
            g->replot();
            QCoreApplication::processEvents();

            // In the scratch folder of the run (kept when a suite fails).
            const QString pdfPath = QDir(QDir::tempPath()).filePath(QStringLiteral("g180.pdf"));
            QString err;
            CHECK180(ml->exportVectorChecked(pdfPath, 0, true, true, QPageSize(QPageSize::Custom),
                                             QPageLayout::Portrait, &err),
                     "180b: PDF export failed: " << err.toStdString());
            QFile f(pdfPath);
            CHECK180(f.open(QIODevice::ReadOnly), "180b: PDF not written");
            const QByteArray pdf = f.readAll();
            f.close();

            QSet<uint> cps;
            int cmaps = 0;
            for (const QByteArray &s : pdfStreams180(pdf)) {
                if (!s.contains("begincmap"))
                    continue;
                ++cmaps;
                cps.unite(cmapCodePoints180(s));
            }
            QStringList baseFonts;
            {
                // fromLatin1(QByteArray) would stop at the first NUL of the binary streams.
                const QRegularExpression re(QStringLiteral("/BaseFont\\s*/([^\\s/>]+)"));
                auto it = re.globalMatch(QString::fromLatin1(pdf.constData(), pdf.size()));
                while (it.hasNext())
                    baseFonts.append(it.next().captured(1));
            }
            QStringList cpList;
            for (uint cp : cps) {
                if (cp >= 0x2E80)
                    cpList.append(hexCp180(cp));
            }
            cpList.sort();
            std::cout << "[INFO] 180b: " << pdf.size() << " bytes, " << cmaps
                      << " ToUnicode CMaps, fonts " << baseFonts.join(QLatin1Char(' ')).toStdString()
                      << "; CJK code points " << cpList.join(QLatin1Char(' ')).toStdString() << "\n";
            CHECK180(cmaps > 0, "180b: no ToUnicode CMap found in the PDF");
            for (uint want : { 0x65E5u, 0x529Bu, 0x5FDCu, 0x8A9Eu, 0x672Cu }) {
                CHECK180(cps.contains(want), "180b: ToUnicode lacks " << hexCp180(want).toStdString());
            }
            for (uint bad : { 0x2F47u, 0x2F12u }) {
                CHECK180(!cps.contains(bad),
                         "180b: ToUnicode maps a glyph to the Kangxi radical "
                                 << hexCp180(bad).toStdString());
            }
            CHECK180(cps.contains(uint('S')) && cps.contains(uint('M')),
                     "180b: Latin letters missing from the ToUnicode maps");
            bool arialFont = false, bizFont = false, yuFont = false;
            for (const QString &bf : baseFonts) {
                arialFont = arialFont || bf.contains(QLatin1String("Arial"), Qt::CaseInsensitive);
                bizFont = bizFont || bf.contains(QLatin1String("BIZ"), Qt::CaseInsensitive);
                yuFont = yuFont || bf.contains(QLatin1String("YuGothic"), Qt::CaseInsensitive);
            }
            CHECK180(arialFont, "180b: no Arial font in the PDF (Latin text not in Arial)");
            CHECK180(bizFont, "180b: no BIZ UDPGothic font in the PDF");
            CHECK180(!yuFont, "180b: Japanese text still drawn with Yu Gothic");
        }
    }

    if (g180Failures == 0)
        std::cout << "[PASS] Suite 180\n";
    else
        std::cerr << "[FAIL] Suite 180: " << g180Failures << " failure(s)\n";
    return g180Failures;
}
