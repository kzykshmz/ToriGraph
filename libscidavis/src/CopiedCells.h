/***************************************************************************
    File                 : CopiedCells.h
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : The cells of a worksheet as Copy puts them on the
                           clipboard, next to the text for other programs.
 ***************************************************************************/

#ifndef COPIED_CELLS_H
#define COPIED_CELLS_H

#include <QByteArray>
#include <QDataStream>
#include <QLocale>
#include <QMimeData>
#include <QString>
#include <QVector>

//! The text on the clipboard does not tell where a cell ends ("Sample 1", "Al, annealed"), a code
//! from a number ("001") or an empty cell at the end from the last line break. What was copied in
//! ToriGraph is therefore pasted from these cells; the text is for the other programs.
struct CopiedCells
{
    enum Kind : quint8 {
        Other, //!< empty cell, date, month, day, formula, or a text left in a numeric column
        Number,
        Text //!< cell of a text column
    };
    struct Cell
    {
        Kind kind = Other;
        double value = 0.0; //!< of a Number
        QString text;
    };

    int headerRows = 0; //!< the first rows hold the column names (and units)
    QVector<QVector<Cell>> rows; //!< all of the same length

    static QString mimeType() { return QStringLiteral("application/x-torigraph-cells"); }

    QByteArray toBytes() const
    {
        QByteArray bytes;
        QDataStream out(&bytes, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_5_12);
        out << qint32(1) << qint32(headerRows) << qint32(rows.size())
            << qint32(rows.isEmpty() ? 0 : rows.first().size());
        for (const QVector<Cell> &row : rows) {
            for (const Cell &cell : row) {
                out << quint8(cell.kind) << cell.text;
                if (cell.kind == Number)
                    out << cell.value;
            }
        }
        return bytes;
    }

    //! False when \a mime holds no cells copied in ToriGraph.
    bool read(const QMimeData *mime)
    {
        if (!mime || !mime->hasFormat(mimeType()))
            return false;
        QDataStream in(mime->data(mimeType()));
        in.setVersion(QDataStream::Qt_5_12);
        qint32 version = 0, header = 0, rowCount = 0, colCount = 0;
        in >> version >> header >> rowCount >> colCount;
        if (in.status() != QDataStream::Ok || version != 1 || rowCount < 1 || colCount < 1
            || header < 0 || header > 2 || header > rowCount)
            return false;
        headerRows = header;
        rows.clear();
        for (qint32 r = 0; r < rowCount; ++r) {
            QVector<Cell> row;
            for (qint32 c = 0; c < colCount; ++c) {
                quint8 kind = 0;
                Cell cell;
                in >> kind >> cell.text;
                if (kind == Number)
                    in >> cell.value;
                if (in.status() != QDataStream::Ok || kind > Text)
                    return false;
                cell.kind = Kind(kind);
                row.append(cell);
            }
            rows.append(row);
        }
        return true;
    }

    //! A number as copied text: as many digits as it takes to read the same number back.
    static QString numberText(const QLocale &locale, double value, char format)
    {
        const QString text = locale.toString(value, format, 16);
        bool ok = false;
        return locale.toDouble(text, &ok) == value && ok ? text
                                                         : locale.toString(value, format, 17);
    }
};

#endif // COPIED_CELLS_H
