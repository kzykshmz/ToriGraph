/***************************************************************************
    File                 : ole_test_suites_233.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 233: import of Origin project files.
                           One lettered block per fixed defect (233a, 233b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "Grid.h"
#include "ImportOPJU.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Table.h"
#include "future/core/column/Column.h"
#ifdef ORIGIN_IMPORT
#include "importOPJ.h"
#endif

#include <QElapsedTimer>
#include <QtEndian>

namespace {
int g233Failures = 0;

void check233(bool ok, const char *what)
{
    if (ok)
        return;
    ++g233Failures;
    std::cerr << "Suite 233 FAIL: " << what << std::endl;
}

struct App233
{
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuitOnLast = QApplication::quitOnLastWindowClosed();
    ApplicationWindow *win = nullptr;
    App233()
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        win = new ApplicationWindow();
        win->setHeadlessMode(true);
        win->confirmCloseTable = win->confirmCloseMatrix = win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = win->confirmCloseFolder = win->confirmCloseNotes = false;
    }
    ~App233()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    ApplicationWindow *operator->() const { return win; }
};

QString sourceFile233(const QString &rel)
{
#ifdef TORIGRAPH_SOURCE_DIR
    return QDir(QStringLiteral(TORIGRAPH_SOURCE_DIR)).filePath(rel);
#else
    return QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../..")).filePath(rel);
#endif
}

bool write233(const QString &path, const QByteArray &bytes)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bytes) == bytes.size();
}

// ---- A small writer of Origin's binary .opju format, laid out as Origin 2018-2024 write it -------
QByteArray le233(quint64 v, int bytes)
{
    QByteArray out;
    for (int b = 0; b < bytes; ++b)
        out.append(static_cast<char>((v >> (8 * b)) & 0xFFU));
    return out;
}

QByteArray leb233(quint64 v)
{
    QByteArray out;
    do {
        const unsigned char b = static_cast<unsigned char>(v & 0x7FU);
        v >>= 7;
        out.append(static_cast<char>(v ? (b | 0x80U) : b));
    } while (v);
    return out;
}

// <80> <length> <run-length code>: 01..7F literals, 80..BF = n + 3 zeros, C0..FF = n + 3 copies
QByteArray header233(const QByteArray &raw)
{
    QByteArray code, literals;
    auto flush = [&]() {
        if (!literals.isEmpty())
            code += static_cast<char>(literals.size()) + literals;
        literals.clear();
    };
    for (int i = 0; i < raw.size();) {
        int run = 1;
        while (i + run < raw.size() && raw[i + run] == raw[i] && run < 66)
            ++run;
        if (run >= 3) {
            flush();
            code += static_cast<char>((raw[i] ? 0xC0U : 0x80U) | static_cast<unsigned>(run - 3));
            if (raw[i])
                code += raw[i];
            i += run;
        } else {
            literals += raw[i++];
            if (literals.size() == 127)
                flush();
        }
    }
    flush();
    return '\x80' + leb233(static_cast<quint64>(code.size())) + code;
}

QByteArray blob233(const QByteArray &bytes)
{
    return bytes.isEmpty() ? QByteArray(1, '\0')
                           : leb233(static_cast<quint64>(bytes.size())) + bytes + '\x0A';
}

QByteArray number233(double v) // a constant with all 8 bytes
{
    quint64 bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return '\x50' + le233(bits, 8);
}

struct Dataset233
{
    QByteArray name; // "Book1_A", "Book1_A@2", "MBook1"
    quint16 type = 0x6121; // 0x20 = may hold texts, 0x0100 = numbers and texts mixed
    int valueSize = 10;
    quint32 rows = 0; // allocated
    quint32 used = 0; // last used row
    QByteArray payload;
    bool unpacked = false;
    QByteArray storage;
};

// numbers, then zeros up to `rows` as Origin pads them
Dataset233 numbers233(const QByteArray &name, const QVector<double> &values, quint32 rows)
{
    Dataset233 ds;
    ds.name = name;
    ds.rows = rows;
    ds.used = static_cast<quint32>(values.size());
    ds.payload = '\x05' + leb233(rows) + "\xFF\xFF" + leb233(rows) + '\0';
    for (double v : values)
        ds.payload += '\x01' + number233(v);
    if (rows > ds.used)
        ds.payload += leb233(2ULL * (rows - ds.used)) + '\x64';
    ds.payload += "\xCE\xFA";
    return ds;
}

QByteArray dataset233(const Dataset233 &ds)
{
    QByteArray h(147, '\0');
    h.replace(0x16, 2, le233(ds.type, 2));
    h.replace(0x19, 4, le233(ds.rows, 4));
    h.replace(0x21, 4, le233(ds.used, 4));
    h[0x3D] = static_cast<char>(ds.valueSize);
    h.replace(0x58, ds.name.size(), ds.name);
    const quint64 packed = ds.unpacked ? 0x2222222222222222ULL : quint64(ds.payload.size());
    return header233(h) + '\x18' + le233(quint64(ds.rows) * ds.valueSize, 8) + le233(packed, 8)
            + QByteArray(8, '\x11') + '\x0A' + ds.payload + blob233(ds.storage)
            + QByteArray(3, '\0');
}

QByteArray window233(const QByteArray &name, const QByteArray &templateName)
{
    QByteArray h(195, '\0');
    h.replace(2, name.size(), name);
    h.replace(0x45, templateName.size(), templateName);
    return header233(h) + blob233(QByteArray(1, '\0')) + blob233("\x01\x0bScript\x04\x01");
}

QByteArray layer233(int cols = 0, int rows = 0)
{
    QByteArray h(385, '\0');
    h[2] = '\xDE';
    h.replace(0x2B, 2, le233(static_cast<quint64>(cols), 2));
    h.replace(0x52, 2, le233(static_cast<quint64>(rows), 2));
    return header233(h) + QByteArray(1, '\0');
}

// designation: 3 = X, 0 = Y, 1 = none
QByteArray column233(int dataset, char designation, const QByteArray &shortName,
                     const QByteArray &label, const QByteArray &storage = QByteArray())
{
    QByteArray h(519, '\0');
    h[0] = '\x10';
    h.replace(4, 2, le233(static_cast<quint64>(dataset), 2));
    h[0x11] = designation;
    h.replace(0x12, shortName.size(), shortName);
    const QByteArray text = label.isEmpty() ? QByteArray() : label + '\0';
    return header233(h) + blob233(storage)
            + blob233(text.isEmpty() ? text : leb233(quint64(text.size())) + text);
}

QByteArray file233(const QList<Dataset233> &sets, const QByteArray &windows, int headerSize = 0x7C)
{
    QByteArray out = QByteArray("CPYUA 4.3811 178\n") + QByteArray(8, '\x01');
    out += static_cast<char>(headerSize) + QByteArray("\0\0\0\x0A", 4);
    out += QByteArray(headerSize, '\x02') + '\x0A' + QByteArray("\0\0\0\0\x0A", 5);
    for (const Dataset233 &ds : sets)
        out += dataset233(ds);
    return out + QByteArray("\0\0\0\0\0\x0A", 6) + windows;
}

QString text233(Table *t, int row, int col)
{
    Column *c = t ? t->column(col) : nullptr;
    return c && c->columnMode() == SciDAVis::ColumnMode::Text && !c->isInvalid(row) ? c->textAt(row)
                                                                                     : QString();
}

bool column233Is(Table *t, int col, const char *name, SciDAVis::PlotDesignation designation,
                 const char *longName, const char *units)
{
    Column *c = t && col < t->numCols() ? t->column(col) : nullptr;
    return c && c->name() == QLatin1String(name) && c->plotDesignation() == designation
            && c->longName() == QLatin1String(longName) && c->units() == QLatin1String(units);
}
} // namespace

int runSuite233ReviewOriginFiles(ApplicationWindow *mw)
{
    g233Failures = 0;
    if (!mw)
        return 1;
    QTemporaryDir dir;

    // 233a: .opju: one table per sheet of a workbook, with the labels and roles of its own columns,
    // the columns in the order of the sheet, and only the used rows; texts stored packed (offsets
    // into a pool) and not packed; a storage tree behind the cells; the older file header.
    for (int headerSize : { 0x7C, 0x7B }) {
        Dataset233 country;
        country.name = "Book1_A";
        country.rows = country.used = 3;
        country.unpacked = true;
        country.payload = QByteArray("\x05\x03") + leb233(7) + "Albania" + leb233(7) + "Austria"
                + leb233(0);
        country.storage = QByteArray("\x01\x0bSYSTEM\x03\0", 10) + QByteArray(300, '\x18')
                + QByteArray("\0\0\0\0\0\x0A", 6);
        const Dataset233 meat = numbers233("Book1_B", { 10.5, 8.9 }, 40);
        // offsets 1, 4, 1 into the pool "ab\0cdcdcdcd\0", a number, then empty rows
        Dataset233 pooled;
        pooled.name = "Book1_A@2";
        pooled.type = 0x5121;
        pooled.rows = 30;
        pooled.used = 4;
        pooled.payload = QByteArray("\x04\x1E\xFF\xFF\x03\x01\x05\x01\x04\x01\0\0", 12)
                + number233(2.5) + QByteArray("\xFF\xFF\x1A\0\x34\x65\xCE\xFA", 8);
        const QByteArray pool = QByteArray("w\x11\x11\x11\x02\0\x01\0\x04\0\0\0", 12)
                + le233(6, 4) + le233(12, 4) + le233(2, 4) + QByteArray("ab\0cdcdcdcd\0", 12);
        // 29 literal bytes, 6 bytes from 2 bytes back, 1 literal byte
        const QByteArray lz4 = QByteArray("\xF2\x0E") + pool.left(29)
                + QByteArray("\x02\0\x10\0", 4);
        pooled.storage = QByteArray("\x01\x11") + "_MSER_STRINGS_PSET" + "\x05\x01"
                + leb233(quint64(lz4.size()) + 4) + '\0' + le233(quint64(pool.size()), 4) + lz4;
        const Dataset233 scores = numbers233("Book1_B@2", { 1.0, 2.0, 3.0, 4.0 }, 30);

        const QByteArray windows = window233("Book1", "ORIGIN") + layer233()
                + column233(1, '\x01', "A", "Country")
                + column233(2, '\0', "B", "Red Meat\r\ng/day\r\nfirst note", QByteArray(200, '\x07'))
                + layer233() + column233(4, '\x03', "B", "Score\r\nmm") + column233(3, '\0', "A", "Row")
                + window233("Graph1", "LINE") + layer233() + column233(2, '\0', "", "");
        const QString path = dir.filePath(QStringLiteral("sheets%1.opju").arg(headerSize));
        write233(path, file233({ country, meat, pooled, scores }, windows, headerSize));

        App233 app;
        QString err;
        ImportOPJU::ImportStats stats;
        const bool ok = ImportOPJU::importFile(app.win, path, &err, &stats);
        check233(ok, "233a: multi-sheet .opju not imported");
        check233(stats.tablesImported == 2, "233a: not one table per sheet");
        Table *t1 = app->table(QStringLiteral("Book1"));
        Table *t2 = app->table(QStringLiteral("Book1@2"));
        check233(t1 && t1->numCols() == 2 && t1->numRows() == 3, "233a: shape of sheet 1");
        check233(column233Is(t1, 0, "A", SciDAVis::noDesignation, "Country", ""),
                 "233a: sheet 1 column A");
        check233(column233Is(t1, 1, "B", SciDAVis::Y, "Red Meat", "g/day")
                         && t1->column(1)->comment() == QLatin1String("first note"),
                 "233a: sheet 1 column B");
        check233(text233(t1, 1, 0) == QLatin1String("Austria"), "233a: unpacked texts");
        check233(t1 && t1->numCols() == 2 && t1->cell(1, 1) == 8.9
                         && t1->column(1)->isInvalid(2),
                 "233a: numbers of sheet 1 / a row past the used rows is not empty");
        check233(t2 && t2->numCols() == 2 && t2->numRows() == 4, "233a: shape of sheet 2");
        check233(column233Is(t2, 0, "B", SciDAVis::X, "Score", "mm")
                         && column233Is(t2, 1, "A", SciDAVis::Y, "Row", ""),
                 "233a: sheet 2 columns, in the order of the sheet");
        check233(text233(t2, 1, 1) == QLatin1String("cdcdcdcd") && text233(t2, 2, 1) == QLatin1String("ab")
                         && text233(t2, 3, 1) == QLocale().toString(2.5),
                 "233a: texts stored as offsets into the text pool");
        check233(stats.graphsSkipped == 1 && stats.datasetsSkipped == 0, "233a: skipped counts");
        check233(!stats.warnings.isEmpty(), "233a: nothing said about the parts not imported");
    }

    // 233b: .opju matrices, numbers without row kinds, and data that cannot be read: it is counted,
    // and neither it nor a damaged part of the file takes the following columns along.
    {
        Dataset233 mat;
        mat.name = "MBook1";
        mat.type = 0x6001;
        mat.valueSize = 8;
        mat.rows = mat.used = 6;
        mat.payload = QByteArray("\x05\x06", 2);
        for (int v = 1; v <= 6; ++v)
            mat.payload += '\x01' + number233(v);
        Dataset233 mask = mat;
        mask.name = "MBook1_2";
        mask.type = 0x6803;
        mask.valueSize = 2;
        mask.unpacked = true;
        mask.payload = QByteArray("\x05\x06\x07\x01\0\x02\0\x03\0\xFF\xFF\x04\x07\0", 14);
        Dataset233 complexData = numbers233("Book2_A.CS", { 1.0 }, 1);
        complexData.type = 0x0201;
        complexData.valueSize = 16;
        const Dataset233 x = numbers233("Book2_A", { 1.0, 2.0 }, 30);
        const Dataset233 y = numbers233("Book2_B", { 3.0, 4.0 }, 30);
        QByteArray damaged = dataset233(numbers233("Book2_C", { 1.0 }, 1));
        damaged[damaged.indexOf('\x18' + le233(10, 8))] = '\x19'; // the descriptor
        QByteArray bytes = file233({ mat, mask, complexData, x }, QByteArray());
        bytes.chop(6);
        bytes += damaged + QByteArray("\0\0\0\0\0\x0A", 6) + dataset233(y)
                + QByteArray("\0\0\0\0\0\x0A", 6);
        bytes += window233("MBook1", "ORIGIN") + layer233(3, 2) + column233(1, '\0', "", "Height\r\nnm")
                + column233(2, '\0', "2", "") + window233("Book2", "ORIGIN") + layer233()
                + column233(4, '\x03', "A", "X") + column233(6, '\0', "B", "Y");
        const QString path = dir.filePath(QStringLiteral("matrix.opju"));
        write233(path, bytes);
        App233 app;
        QString err;
        ImportOPJU::ImportStats stats;
        check233(ImportOPJU::importFile(app.win, path, &err, &stats),
                 "233b: .opju with matrices not imported");
        Matrix *m = app->matrix(QStringLiteral("MBook1"));
        Matrix *m2 = app->matrix(QStringLiteral("MBook1@2"));
        check233(m && m->numRows() == 2 && m->numCols() == 3 && m->cell(0, 2) == 3.0
                         && m->cell(1, 0) == 4.0,
                 "233b: matrix values");
        check233(m2 && m2->cell(1, 0) == -1.0 && m2->cell(1, 2) == 7.0, "233b: 16-bit matrix");
        Table *t = app->table(QStringLiteral("Book2"));
        check233(t && t->numCols() == 2 && t->numRows() == 2 && t->cell(1, 1) == 4.0
                         && column233Is(t, 0, "A", SciDAVis::X, "X", "")
                         && column233Is(t, 1, "B", SciDAVis::Y, "Y", ""),
                 "233b: columns next to unreadable data");
        check233(stats.datasetsSkipped == 2, "233b: unreadable datasets not counted");
    }

    // 233c: importing a file with a "Book1" into a project that has one: the name still means the
    // user's own window afterwards. The same for a table made by a command (fit report etc.).
    {
        App233 app;
        Table *own = app->newTable(QStringLiteral("Data1"), 3, 2);
        Matrix *ownMatrix = app->newMatrix(QStringLiteral("M1"), 2, 2);
        const Dataset233 a = numbers233("Data1_A", { 5.0 }, 1);
        Dataset233 mat;
        mat.name = "M1";
        mat.type = 0x6001;
        mat.valueSize = 8;
        mat.rows = mat.used = 1;
        mat.payload = QByteArray("\x05\x01\x01", 3) + number233(1.0);
        const QString path = dir.filePath(QStringLiteral("own.opju"));
        write233(path, file233({ a, mat },
                               window233("Data1", "ORIGIN") + layer233() + column233(1, '\x03', "A", "")
                                       + window233("M1", "ORIGIN") + layer233(1, 1)
                                       + column233(2, '\0', "", "")));
        QString err;
        ImportOPJU::ImportStats stats;
        ImportOPJU::importFile(app.win, path, &err, &stats);
        check233(stats.tablesImported == 1, "233c: .opju not imported");
        check233(app->table(QStringLiteral("Data1")) == own,
                 "233c: after an .opju import the user's table name means the imported table");
        check233(app->matrix(QStringLiteral("M1")) == ownMatrix,
                 "233c: after an .opju import the user's matrix name means the imported matrix");
        app->newTable(QStringLiteral("Data1"), 1, 1);
        app->newMatrix(QStringLiteral("M1"), 1, 1);
        check233(app->table(QStringLiteral("Data1")) == own
                         && app->matrix(QStringLiteral("M1")) == ownMatrix,
                 "233c: a second window made with the same name took the name over");
    }

#ifdef ORIGIN_IMPORT
    // 233d: .opj: label lines become Long Name, units and comment
    // without Origin's internal "@${...}"; the axis titles %(?X) and %(?Y) come from the columns.
    {
        QFile f(sourceFile233(QStringLiteral("test/USstates.opj")));
        check233(f.open(QIODevice::ReadOnly), "233d: test/USstates.opj");
        App233 app;
        Table *own = app->newTable(QStringLiteral("USstates"), 3, 2);
        const QString path = sourceFile233(QStringLiteral("test/USstates.opj"));
        ImportOPJ importer(app.win, path, QString());
        check233(importer.error() == 0, "233d: USstates.opj not imported");
        check233(app->table(QStringLiteral("USstates")) == own,
                 "233d: after an .opj import the user's table name means the imported table");
        int graphs = 0;
        for (MyWidget *w : app->windowsList()) {
            auto *ml = qobject_cast<MultiLayer *>(w);
            if (!ml || !ml->activeGraph())
                continue;
            ++graphs;
            check233(ml->activeGraph()->curves() == 1
                             && ml->activeGraph()->curve(0)->title().text().startsWith(
                                     QStringLiteral("USstates"))
                             && !own->name().isEmpty()
                             && !ml->activeGraph()->curve(0)->title().text().startsWith(
                                     QStringLiteral("USstates_")),
                     "233d: the imported curve plots the user's own table");
        }
        check233(graphs == 1, "233d: number of graphs");
    }
    {
        QFile f(sourceFile233(QStringLiteral("test/Histo.opj")));
        check233(f.open(QIODevice::ReadOnly), "233d: test/Histo.opj");
        QByteArray bytes = f.readAll();
        const QByteArray label = le233(0x16, 4) + "\nRegion Label" + QByteArray(10, '\0');
        const QByteArray text =
                QByteArray("Region\r\nmm\\+(2)\r\nnote@${[0|3|SYSTEM|6|3762604260]}[135]\n") + '\0';
        check233(bytes.contains(label), "233d: no label to replace");
        bytes.replace(label, le233(quint64(text.size()), 4) + '\n' + text);
        const QString path = dir.filePath(QStringLiteral("labels.opj"));
        write233(path, bytes);
        App233 app;
        ImportOPJ importer(app.win, path, QString());
        Table *t = app->table(QStringLiteral("Histo2"));
        Column *c = t ? t->column(0) : nullptr;
        check233(c && c->longName() == QLatin1String("Region") && c->units() == QLatin1String("mm\\+(2)")
                         && c->comment() == QLatin1String("note"),
                 "233d: .opj column label not split into Long Name, units and comment");
    }
#endif

    // 233e: 400 000 cells of an .opju were written one command each (4 min).
    {
        Dataset233 big;
        big.name = "Big_A";
        big.rows = big.used = 400000;
        big.payload = '\x05' + leb233(400000) + "\xFF\xFF" + leb233(400000) + '\0' + leb233(799998)
                + number233(1.25) + '\x01' + '\x65' + "\xCE\xFA";
        const QString path = dir.filePath(QStringLiteral("big.opju"));
        write233(path, file233({ big },
                               window233("Big", "ORIGIN") + layer233() + column233(1, '\0', "A", "")));
        App233 app;
        QElapsedTimer timer;
        timer.start();
        ImportOPJU::importFile(app.win, path);
        check233(timer.elapsed() < 20000, "233e: import of 400 000 cells took more than 20 s");
        Table *t = app->table(QStringLiteral("Big"));
        check233(t && t->numRows() == 400000 && t->cell(399998, 0) == 1.25
                         && t->column(0)->isInvalid(399999),
                 "233e: cells");
    }

    // 233f: "From Current Graph" of the style preset manager keeps the frame of the graph.
    {
        App233 app;
        MultiLayer *ml = app->newGraph(QStringLiteral("Frame"));
        for (Graph::FramePreset frame : { Graph::FrameBoxInwardTicks, Graph::FrameBoxPlainOpposite,
                                          Graph::FrameOpenL, Graph::FrameZeroCrossed }) {
            ml->activeGraph()->applyFramePreset(frame);
            check233(ml->captureStylePresetSpec(QStringLiteral("p")).framePreset == int(frame),
                     "233f: captured preset has another frame than the graph");
        }
    }

    if (g233Failures == 0)
        std::cout << "[PASS] Suite 233 passed.\n";
    return g233Failures == 0 ? 0 : 1;
}
