#include "ole_test_common.h"
#include "PptxExport.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QXmlStreamReader>

// =============================================================================
// Suite 118: Zero-COM PowerPoint (.pptx) export (PptxExport.cpp) on decks that PowerPoint
// itself saved.
//   118a Appending to a PowerPoint-saved deck (OLE frame re-saved as mc:AlternateContent with
//        a VML drawing, an animation, sections, media/embedding names already taken, gaps in
//        the relationship ids, Default content types for emf/bin) twice in a row:
//        - the existing slide, its relationships, embedding and media are kept byte for byte
//        - new part names, slide ids and relationship ids do not collide
//        - every new slide is listed in the last section, every part has a content type,
//          every relationship target exists, every r:id used on a slide has a relationship
//        - shape ids are unique per slide; frames lie on the 4:3 slide of the deck
//        - each new oleObject*.bin opens with loadPayloadFromStorage (double-click editing)
//   118b The Python SDK keeps the same shape names / alt text (torigraph.pptx), so that
//        export_graphs_to_pptx(replace=True) finds frames written here.
// =============================================================================

namespace {

int g118Failures = 0;

#define CHECK118(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g118Failures;                                                                        \
        }                                                                                          \
    } while (0)

const char kXml118[] = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n";
const char kNs118[] = " xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\""
                      " xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\""
                      " xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\"";
const char kRel118[] = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/";

QByteArray x118(const QString &body)
{
    return QByteArray(kXml118) + body.toUtf8();
}

QString rels118(const QList<QStringList> &rels)
{
    QString s = QStringLiteral(
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
    for (const QStringList &r : rels)
        s += QStringLiteral("<Relationship Id=\"%1\" Type=\"%2%3\" Target=\"%4\"/>")
                     .arg(r.at(0), QLatin1String(kRel118), r.at(1), r.at(2));
    return s + QStringLiteral("</Relationships>");
}

// A deck as PowerPoint 2016+ saves it (trimmed to what matters here).
QHash<QString, QByteArray> powerPointDeck118(const QByteArray &oldOle, const QByteArray &oldEmf)
{
    QHash<QString, QByteArray> p;
    const QString ctPml = QStringLiteral("application/vnd.openxmlformats-officedocument.presentationml.");
    p["[Content_Types].xml"] = x118(
            QStringLiteral("<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
                           "<Default Extension=\"emf\" ContentType=\"image/x-emf\"/>"
                           "<Default Extension=\"bin\" ContentType=\"application/vnd.openxmlformats-officedocument.oleObject\"/>"
                           "<Default Extension=\"vml\" ContentType=\"application/vnd.openxmlformats-officedocument.vmlDrawing\"/>"
                           "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
                           "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
                           "<Override PartName=\"/ppt/presentation.xml\" ContentType=\"%1presentation.main+xml\"/>"
                           "<Override PartName=\"/ppt/slideMasters/slideMaster1.xml\" ContentType=\"%1slideMaster+xml\"/>"
                           "<Override PartName=\"/ppt/slideLayouts/slideLayout1.xml\" ContentType=\"%1slideLayout+xml\"/>"
                           "<Override PartName=\"/ppt/slideLayouts/slideLayout2.xml\" ContentType=\"%1slideLayout+xml\"/>"
                           "<Override PartName=\"/ppt/slides/slide1.xml\" ContentType=\"%1slide+xml\"/>"
                           "<Override PartName=\"/ppt/slides/slide2.xml\" ContentType=\"%1slide+xml\"/>"
                           "<Override PartName=\"/ppt/theme/theme1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.theme+xml\"/>"
                           "</Types>")
                    .arg(ctPml));
    p["_rels/.rels"] = x118(rels118({ { "rId1", "officeDocument", "ppt/presentation.xml" } }));
    // rId gaps and a slide id above 256, two sections (the second without slides yet)
    p["ppt/presentation.xml"] = x118(
            QStringLiteral("<p:presentation%1 saveSubsetFonts=\"1\">\r\n"
                           "  <p:sldMasterIdLst><p:sldMasterId id=\"2147483648\" r:id=\"rId1\"/></p:sldMasterIdLst>\r\n"
                           "  <p:sldIdLst>\r\n    <p:sldId id=\"256\" r:id=\"rId7\"/>\r\n"
                           "    <p:sldId id=\"261\" r:id=\"rId9\"/>\r\n  </p:sldIdLst>\r\n"
                           "  <p:sldSz cx=\"9144000\" cy=\"6858000\" type=\"screen4x3\"/>"
                           "<p:notesSz cx=\"6858000\" cy=\"9144000\"/>\r\n"
                           "  <p:extLst><p:ext uri=\"{521415D9-36F7-43E2-AB2F-B90AF26B5E84}\">"
                           "<p14:sectionLst xmlns:p14=\"http://schemas.microsoft.com/office/powerpoint/2010/main\">"
                           "<p14:section name=\"Intro\" id=\"{6C2A5C3B-1111-4C55-9A0E-0B5D6E7F8A01}\">"
                           "<p14:sldIdLst><p14:sldId id=\"256\"/><p14:sldId id=\"261\"/></p14:sldIdLst></p14:section>"
                           "<p14:section name=\"Results\" id=\"{6C2A5C3B-2222-4C55-9A0E-0B5D6E7F8A02}\">"
                           "<p14:sldIdLst/></p14:section>"
                           "</p14:sectionLst></p:ext></p:extLst>\r\n</p:presentation>")
                    .arg(QLatin1String(kNs118)));
    p["ppt/_rels/presentation.xml.rels"] = x118(rels118({ { "rId1", "slideMaster", "slideMasters/slideMaster1.xml" },
                                                          { "rId7", "slide", "slides/slide1.xml" },
                                                          { "rId9", "slide", "slides/slide2.xml" },
                                                          { "rId4", "theme", "theme/theme1.xml" } }));
    const QString spTree0 = QStringLiteral(
            "<p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>"
            "<p:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/>"
            "<a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"0\" cy=\"0\"/></a:xfrm></p:grpSpPr>");
    p["ppt/slideMasters/slideMaster1.xml"] = x118(
            QStringLiteral("<p:sldMaster%1><p:cSld><p:spTree>%2</p:spTree></p:cSld>"
                           "<p:clrMap bg1=\"lt1\" tx1=\"dk1\" bg2=\"lt2\" tx2=\"dk2\" accent1=\"accent1\" "
                           "accent2=\"accent2\" accent3=\"accent3\" accent4=\"accent4\" accent5=\"accent5\" "
                           "accent6=\"accent6\" hlink=\"hlink\" folHlink=\"folHlink\"/>"
                           "<p:sldLayoutIdLst><p:sldLayoutId id=\"2147483649\" r:id=\"rId1\"/>"
                           "<p:sldLayoutId id=\"2147483650\" r:id=\"rId2\"/></p:sldLayoutIdLst></p:sldMaster>")
                    .arg(QLatin1String(kNs118), spTree0));
    p["ppt/slideMasters/_rels/slideMaster1.xml.rels"] =
            x118(rels118({ { "rId1", "slideLayout", "../slideLayouts/slideLayout1.xml" },
                           { "rId2", "slideLayout", "../slideLayouts/slideLayout2.xml" },
                           { "rId3", "theme", "../theme/theme1.xml" } }));
    p["ppt/slideLayouts/slideLayout1.xml"] = x118(
            QStringLiteral("<p:sldLayout%1 type=\"title\" preserve=\"1\"><p:cSld name=\"Title\"><p:spTree>%2"
                           "<p:sp><p:nvSpPr><p:cNvPr id=\"2\" name=\"Title 1\"/><p:cNvSpPr/>"
                           "<p:nvPr><p:ph type=\"ctrTitle\"/></p:nvPr></p:nvSpPr><p:spPr/></p:sp>"
                           "</p:spTree></p:cSld></p:sldLayout>")
                    .arg(QLatin1String(kNs118), spTree0));
    p["ppt/slideLayouts/slideLayout2.xml"] = x118(
            QStringLiteral("<p:sldLayout%1 type=\"blank\" preserve=\"1\"><p:cSld name=\"Blank\"><p:spTree>%2"
                           "</p:spTree></p:cSld></p:sldLayout>")
                    .arg(QLatin1String(kNs118), spTree0));
    for (const char *lp : { "ppt/slideLayouts/_rels/slideLayout1.xml.rels",
                            "ppt/slideLayouts/_rels/slideLayout2.xml.rels" })
        p[QString::fromLatin1(lp)] =
                x118(rels118({ { "rId1", "slideMaster", "../slideMasters/slideMaster1.xml" } }));
    p["ppt/theme/theme1.xml"] =
            x118(QStringLiteral("<a:theme xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
                                "name=\"Office\"><a:themeElements/></a:theme>"));
    // slide 1: a ToriGraph frame after a PowerPoint save, with an entrance animation on it
    const QString frame = QStringLiteral(
            "<p:graphicFrame><p:nvGraphicFramePr><p:cNvPr id=\"4\" name=\"ToriGraphOLE:Old1\" "
            "descr=\"torigraph:Old1\"/><p:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect=\"1\"/>"
            "</p:cNvGraphicFramePr><p:nvPr/></p:nvGraphicFramePr><p:xfrm><a:off x=\"914400\" y=\"914400\"/>"
            "<a:ext cx=\"3000000\" cy=\"3000000\"/></p:xfrm><a:graphic><a:graphicData "
            "uri=\"http://schemas.openxmlformats.org/presentationml/2006/ole\">%1</a:graphicData>"
            "</a:graphic></p:graphicFrame>");
    const QString oleChoice = QStringLiteral(
            "<p:oleObj spid=\"_x0000_s1028\" name=\"ToriGraph Graph\" r:id=\"rId3\" imgW=\"3000000\" "
            "imgH=\"3000000\" progId=\"ToriGraph.Graph.1\"><p:embed/></p:oleObj>");
    const QString oleFallback = QStringLiteral(
            "<p:oleObj name=\"ToriGraph Graph\" r:id=\"rId3\" imgW=\"3000000\" imgH=\"3000000\" "
            "progId=\"ToriGraph.Graph.1\"><p:embed/><p:pic><p:nvPicPr><p:cNvPr id=\"0\" name=\"\"/>"
            "<p:cNvPicPr/><p:nvPr/></p:nvPicPr><p:blipFill><a:blip r:embed=\"rId4\"/><a:stretch>"
            "<a:fillRect/></a:stretch></p:blipFill><p:spPr><a:xfrm><a:off x=\"914400\" y=\"914400\"/>"
            "<a:ext cx=\"3000000\" cy=\"3000000\"/></a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/>"
            "</a:prstGeom></p:spPr></p:pic></p:oleObj>");
    p["ppt/slides/slide1.xml"] = x118(
            QStringLiteral("<p:sld%1 xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\">"
                           "<p:cSld><p:spTree>%2<mc:AlternateContent><mc:Choice "
                           "xmlns:v=\"urn:schemas-microsoft-com:vml\" Requires=\"v\">%3</mc:Choice>"
                           "<mc:Fallback>%4</mc:Fallback></mc:AlternateContent></p:spTree></p:cSld>"
                           "<p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr><p:timing><p:tnLst><p:par>"
                           "<p:cTn id=\"1\" dur=\"indefinite\" restart=\"never\" nodeType=\"tmRoot\">"
                           "<p:childTnLst><p:set><p:cBhvr><p:cTn id=\"2\" dur=\"1\"/><p:tgtEl>"
                           "<p:spTgt spid=\"4\"/></p:tgtEl><p:attrNameLst><p:attrName>style.visibility"
                           "</p:attrName></p:attrNameLst></p:cBhvr><p:to><p:strVal val=\"visible\"/>"
                           "</p:to></p:set></p:childTnLst></p:cTn></p:par></p:tnLst></p:timing></p:sld>")
                    .arg(QLatin1String(kNs118), spTree0, frame.arg(oleChoice), frame.arg(oleFallback)));
    p["ppt/slides/_rels/slide1.xml.rels"] =
            x118(rels118({ { "rId2", "slideLayout", "../slideLayouts/slideLayout1.xml" },
                           { "rId1", "vmlDrawing", "../drawings/vmlDrawing1.vml" },
                           { "rId3", "oleObject", "../embeddings/oleObject1.bin" },
                           { "rId4", "image", "../media/image1.emf" } }));
    p["ppt/drawings/vmlDrawing1.vml"] = QByteArray(
            "<xml xmlns:v=\"urn:schemas-microsoft-com:vml\" xmlns:o=\"urn:schemas-microsoft-com:office:office\">"
            "<v:shape id=\"_x0000_s1028\" o:ole=\"\"/></xml>");
    p["ppt/embeddings/oleObject1.bin"] = oldOle;
    p["ppt/media/image1.emf"] = oldEmf;
    p["ppt/slides/slide2.xml"] =
            x118(QStringLiteral("<p:sld%1><p:cSld><p:spTree>%2</p:spTree></p:cSld></p:sld>")
                         .arg(QLatin1String(kNs118), spTree0));
    p["ppt/slides/_rels/slide2.xml.rels"] =
            x118(rels118({ { "rId1", "slideLayout", "../slideLayouts/slideLayout2.xml" } }));
    return p;
}

bool readZip118(const QString &path, QHash<QString, QByteArray> *parts, QStringList *order,
                QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *err = QStringLiteral("cannot open");
        return false;
    }
    torizip::ZipArchive za;
    if (!za.openData(f.readAll(), err))
        return false;
    for (int i = 0; i < za.entries().size(); ++i) {
        QByteArray d;
        if (!za.extract(i, d, err))
            return false;
        if (za.entries().at(i).crc32 != torizip::ZipWriter::crc32(d)) {
            *err = QStringLiteral("CRC ") + za.entries().at(i).name;
            return false;
        }
        if (parts->contains(za.entries().at(i).name)) {
            *err = QStringLiteral("duplicate entry ") + za.entries().at(i).name;
            return false;
        }
        parts->insert(za.entries().at(i).name, d);
        order->append(za.entries().at(i).name);
    }
    return true;
}

QString dirOf118(const QString &part)
{
    const int i = part.lastIndexOf(QLatin1Char('/'));
    return i < 0 ? QString() : part.left(i);
}

QString resolve118(const QString &baseDir, const QString &target)
{
    return QDir::cleanPath(baseDir.isEmpty() ? target : baseDir + QLatin1Char('/') + target);
}

// (Id, Type suffix, Target) of a .rels part
QList<QStringList> parseRels118(const QByteArray &xml)
{
    QList<QStringList> out;
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement() && r.name() == QLatin1String("Relationship"))
            out << (QStringList() << r.attributes().value("Id").toString()
                                  << r.attributes().value("Type").toString().section('/', -1)
                                  << r.attributes().value("Target").toString());
    }
    return out;
}

QString relsOf118(const QString &part)
{
    return dirOf118(part) + QStringLiteral("/_rels/") + part.section('/', -1) + QStringLiteral(".rels");
}

} // namespace

int runSuite118PptxZeroComRegressions(ApplicationWindow * /*mw*/)
{
    g118Failures = 0;
    ApplicationWindow *w = new ApplicationWindow();
    w->applyUserSettings();
    w->setHeadlessMode(true);
    w->confirmCloseTable = false;
    w->confirmClosePlot2D = false;
    w->confirmClosePlot3D = false;
    w->confirmCloseFolder = false;
    struct Guard
    {
        ApplicationWindow *w;
        ~Guard()
        {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
    } guard{ w };

    Table *t = w->newTable(5, 2, QStringLiteral("Stress118"), "data");
    for (int r = 0; r < 5; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r * r);
    }
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << (t->name() + "_2"), Graph::LineSymbols);
    CHECK_COND(ml, "118: graph");
    ToriGraphPptx::SlideItem base;
    QString err;
    CHECK_COND(ToriGraphPptx::buildSlideItem(w, ml, &base, &err) && !base.oleBytes.isEmpty(),
               "118: buildSlideItem " << err.toStdString());

    QTemporaryDir tmp;
    CHECK_COND(tmp.isValid(), "118: temp dir");

    // ---- 118a. append to a PowerPoint-saved deck, twice ------------------------------------
    const QByteArray oldOle = QByteArray("old ole object, not touched");
    const QByteArray oldEmf = QByteArray("old preview, not touched");
    const QHash<QString, QByteArray> deck0 = powerPointDeck118(oldOle, oldEmf);
    const QString path = QDir(tmp.path()).filePath(QString::fromUtf8("発表 スライド 118.pptx"));
    {
        torizip::ZipWriter zw;
        zw.addFile("[Content_Types].xml", deck0.value("[Content_Types].xml"),
                   torizip::ZipWriter::Compression::Deflate, &err);
        for (auto it = deck0.cbegin(); it != deck0.cend(); ++it)
            if (it.key() != QLatin1String("[Content_Types].xml"))
                zw.addFile(it.key(), it.value(), torizip::ZipWriter::Compression::Deflate, &err);
        QFile f(path);
        CHECK_COND(f.open(QIODevice::WriteOnly) && f.write(zw.finish()) > 0, "118a: write deck");
    }

    QVector<ToriGraphPptx::SlideItem> items;
    for (const char *n : { "A118", "B118", "C118" }) {
        ToriGraphPptx::SlideItem it = base;
        it.graphName = QString::fromLatin1(n);
        items << it;
    }
    ToriGraphPptx::DeckOptions opt;
    opt.appendToExisting = true;
    opt.perSlide = 2;
    opt.scalePercent = 140.0;
    const ToriGraphPptx::DeckResult r1 = ToriGraphPptx::writeDeck(path, items, opt);
    CHECK_COND(r1.ok, "118a: first append failed: " << r1.error.toStdString());
    CHECK118(r1.appended && r1.newSlides == 2 && r1.slideCount == 4, "118a: first append counts "
                     << r1.newSlides << "/" << r1.slideCount);
    CHECK118(r1.slideWidth == 9144000 && r1.slideHeight == 6858000, "118a: 4:3 size of the deck");
    opt.perSlide = 1;
    const ToriGraphPptx::DeckResult r2 = ToriGraphPptx::writeDeck(path, items.mid(1, 2), opt);
    CHECK_COND(r2.ok, "118a: second append failed: " << r2.error.toStdString());
    CHECK118(r2.newSlides == 2 && r2.slideCount == 6 && r2.placements.size() == 2
                     && r2.placements[0].slide == 5 && r2.placements[1].slide == 6,
             "118a: second append counts " << r2.newSlides << "/" << r2.slideCount);

    QHash<QString, QByteArray> parts;
    QStringList order;
    CHECK_COND(readZip118(path, &parts, &order, &err), "118a: zip: " << err.toStdString());
    CHECK118(order.value(0) == QLatin1String("[Content_Types].xml"), "118a: first ZIP entry");

    // existing parts byte for byte
    for (const char *keep : { "ppt/slides/slide1.xml", "ppt/slides/_rels/slide1.xml.rels",
                              "ppt/slides/slide2.xml", "ppt/drawings/vmlDrawing1.vml",
                              "ppt/embeddings/oleObject1.bin", "ppt/media/image1.emf",
                              "ppt/slideLayouts/slideLayout1.xml" })
        CHECK118(parts.value(QString::fromLatin1(keep)) == deck0.value(QString::fromLatin1(keep)),
                 "118a: existing part changed: " << keep);

    // content types: every part covered (Default or Override), no duplicate Override
    QHash<QString, QString> defaults, overrides;
    {
        QXmlStreamReader r(parts.value("[Content_Types].xml"));
        while (!r.atEnd()) {
            r.readNext();
            if (!r.isStartElement())
                continue;
            if (r.name() == QLatin1String("Default"))
                defaults.insert(r.attributes().value("Extension").toString().toLower(),
                                r.attributes().value("ContentType").toString());
            if (r.name() == QLatin1String("Override")) {
                const QString pn = r.attributes().value("PartName").toString().toLower();
                CHECK118(!overrides.contains(pn), "118a: duplicate Override " << pn.toStdString());
                overrides.insert(pn, r.attributes().value("ContentType").toString());
            }
        }
        CHECK118(!r.hasError(), "118a: [Content_Types].xml not well-formed");
    }
    for (const QString &n : order) {
        if (n == QLatin1String("[Content_Types].xml"))
            continue;
        const QString ext = n.section('.', -1).toLower();
        CHECK118(overrides.contains(QLatin1Char('/') + n.toLower()) || defaults.contains(ext),
                 "118a: no content type for " << n.toStdString());
        if (n.startsWith(QLatin1String("ppt/slides/slide")))
            CHECK118(overrides.value(QLatin1Char('/') + n.toLower()).endsWith("slide+xml"),
                     "118a: slide content type " << n.toStdString());
    }

    // relationships: unique ids, targets present, every r:id/r:embed on a slide resolvable
    for (const QString &n : order) {
        if (!n.endsWith(QLatin1String(".rels")))
            continue;
        const QString srcDir = dirOf118(dirOf118(n));
        QSet<QString> ids;
        for (const QStringList &rel : parseRels118(parts.value(n))) {
            CHECK118(!ids.contains(rel.at(0)), "118a: duplicate rel id " << rel.at(0).toStdString()
                                                                         << " in " << n.toStdString());
            ids.insert(rel.at(0));
            CHECK118(parts.contains(resolve118(srcDir, rel.at(2))),
                     "118a: " << n.toStdString() << " " << rel.at(0).toStdString()
                              << " target missing " << rel.at(2).toStdString());
        }
        const QString src = resolve118(srcDir, n.section('/', -1).chopped(5));
        if (src.endsWith(QLatin1String(".xml")) && parts.contains(src)) {
            const QRegularExpression rx(QStringLiteral("\\br:(?:id|embed|link)=\"([^\"]+)\""));
            auto m = rx.globalMatch(QString::fromUtf8(parts.value(src)));
            while (m.hasNext()) {
                const QString id = m.next().captured(1);
                CHECK118(ids.contains(id), "118a: " << src.toStdString() << " uses " << id.toStdString()
                                                    << " without a relationship");
            }
        }
    }

    // presentation: slide ids unique, all in a section (the new ones in the last), order kept
    const QString pres = QString::fromUtf8(parts.value("ppt/presentation.xml"));
    QStringList mainIds, secIds, lastSecIds;
    {
        QXmlStreamReader r(pres);
        bool inLast = false;
        while (!r.atEnd()) {
            r.readNext();
            if (r.isStartElement() && r.name() == QLatin1String("section"))
                inLast = r.attributes().value("name") == QLatin1String("Results");
            if (r.isStartElement() && r.name() == QLatin1String("sldId")) {
                const QString id = r.attributes().value("id").toString();
                if (r.prefix() == QLatin1String("p"))
                    mainIds << id;
                else {
                    secIds << id;
                    if (inLast)
                        lastSecIds << id;
                }
            }
        }
        CHECK118(!r.hasError(), "118a: presentation.xml not well-formed");
    }
    CHECK118(mainIds.size() == 6 && QSet<QString>(mainIds.begin(), mainIds.end()).size() == 6
                     && mainIds.value(0) == QLatin1String("256") && mainIds.value(1) == QLatin1String("261"),
             "118a: slide id list " << mainIds.join(',').toStdString());
    CHECK118(QSet<QString>(secIds.begin(), secIds.end()) == QSet<QString>(mainIds.begin(), mainIds.end())
                     && lastSecIds == mainIds.mid(2),
             "118a: new slides must be in the last section: " << lastSecIds.join(',').toStdString());
    CHECK118(pres.contains(QStringLiteral("type=\"screen4x3\"")), "118a: sldSz attributes kept");

    // the new slides: shape ids, frame on the slide, naming shared with the SDK, OLE readable
    const QList<QStringList> presRels = parseRels118(parts.value("ppt/_rels/presentation.xml.rels"));
    QSet<QString> newSlides;
    for (const QStringList &rel : presRels)
        if (rel.at(1) == QLatin1String("slide") && rel.at(2) != QLatin1String("slides/slide1.xml")
            && rel.at(2) != QLatin1String("slides/slide2.xml"))
            newSlides.insert(resolve118("ppt", rel.at(2)));
    CHECK118(newSlides.size() == 4, "118a: 4 new slide parts, got " << newSlides.size());
    int oleFrames = 0;
    QSet<QString> oleParts;
    for (const QString &sp : newSlides) {
        const QByteArray sx = parts.value(sp);
        QXmlStreamReader r(sx);
        QSet<int> shapeIds;
        QString name, descr;
        qint64 x = -1, y = -1, cx = 0, cy = 0;
        bool inFrameXfrm = false;
        while (!r.atEnd()) {
            r.readNext();
            if (r.isStartElement() && r.name() == QLatin1String("cNvPr")) {
                const int id = r.attributes().value("id").toInt();
                CHECK118(!shapeIds.contains(id), "118a: duplicate shape id " << id << " on "
                                                                              << sp.toStdString());
                shapeIds.insert(id);
                if (name.isEmpty()) {
                    name = r.attributes().value("name").toString();
                    descr = r.attributes().value("descr").toString();
                }
            }
            if (r.isStartElement() && r.name() == QLatin1String("xfrm") && r.prefix() == QLatin1String("p"))
                inFrameXfrm = true;
            if (inFrameXfrm && r.isStartElement() && r.name() == QLatin1String("off")) {
                x = r.attributes().value("x").toLongLong();
                y = r.attributes().value("y").toLongLong();
            }
            if (inFrameXfrm && r.isStartElement() && r.name() == QLatin1String("ext")) {
                cx = r.attributes().value("cx").toLongLong();
                cy = r.attributes().value("cy").toLongLong();
                inFrameXfrm = false;
            }
            if (r.isStartElement() && r.name() == QLatin1String("oleObj")) {
                ++oleFrames;
                CHECK118(r.attributes().value("progId") == QLatin1String("ToriGraph.Graph.1"),
                         "118a: progId");
                const QString rid = r.attributes().value("http://schemas.openxmlformats.org/"
                                                          "officeDocument/2006/relationships",
                                                          "id")
                                            .toString();
                for (const QStringList &rel : parseRels118(parts.value(relsOf118(sp))))
                    if (rel.at(0) == rid)
                        oleParts.insert(resolve118(dirOf118(sp), rel.at(2)));
            }
        }
        CHECK118(!r.hasError(), "118a: " << sp.toStdString() << " not well-formed");
        CHECK118(name.startsWith(QLatin1String("ToriGraphOLE:")) && descr == QLatin1String("torigraph:")
                                 + name.mid(13),
                 "118b: shape name / alt text shared with the SDK: " << name.toStdString());
        CHECK118(x >= 0 && y >= 0 && cx > 0 && cy > 0 && x + cx <= 9144000 && y + cy <= 6858000,
                 "118a: frame off the 4:3 slide " << x << "," << y << " " << cx << "x" << cy);
    }
    CHECK118(oleFrames == 5, "118a: 5 OLE frames, got " << oleFrames);
    CHECK118(oleParts.size() == 5 && !oleParts.contains(QStringLiteral("ppt/embeddings/oleObject1.bin")),
             "118a: new embeddings must not reuse oleObject1.bin");
    for (const QString &op : oleParts) {
        const QByteArray bin = parts.value(op);
        CHECK118(bin.startsWith(QByteArray::fromHex("D0CF11E0A1B11AE1")), "118a: not OLE2 " << op.toStdString());
        if (!bin.startsWith(QByteArray::fromHex("D0CF11E0A1B11AE1")))
            continue;
        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, SIZE_T(bin.size()));
        memcpy(GlobalLock(hg), bin.constData(), size_t(bin.size()));
        GlobalUnlock(hg);
        Microsoft::WRL::ComPtr<ILockBytes> lb;
        Microsoft::WRL::ComPtr<IStorage> stg;
        CHECK118(SUCCEEDED(CreateILockBytesOnHGlobal(hg, TRUE, &lb))
                         && SUCCEEDED(StgOpenStorageOnILockBytes(lb.Get(), nullptr,
                                                                 STGM_READ | STGM_SHARE_EXCLUSIVE,
                                                                 nullptr, 0, &stg)),
                 "118a: storage " << op.toStdString());
        if (!stg)
            continue;
        SciDAVisOle::OleGraphPayload payload;
        CHECK118(SUCCEEDED(SciDAVisOle::loadPayloadFromStorage(stg.Get(), &payload))
                         && payload.targetWindow == ml->name()
                         && QString::fromUtf8(payload.projectBytes).contains("Stress118"),
                 "118a: payload of " << op.toStdString());
    }

    if (g118Failures == 0) {
        std::cout << "[PASS] Suite 118: Zero-COM PowerPoint export on PowerPoint-saved decks"
                  << std::endl;
        return 0;
    }
    std::cerr << "[FAIL] Suite 118 failed with " << g118Failures << " failure(s)." << std::endl;
    return 1;
}
