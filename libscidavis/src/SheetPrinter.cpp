/***************************************************************************
    File                 : SheetPrinter.cpp
    Project              : ToriGraph
    Description          : Prints a worksheet or matrix on paper or into a PDF file.
 ***************************************************************************/
#include "SheetPrinter.h"
#include "Plot.h"

#include <QHeaderView>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QTableView>
#include <QVector>

void SheetPrinter::print(const QTableView *view, const QString &fileName, const QFont &font,
                         const std::function<QString(int row, int col)> &cellText)
{
    const QAbstractItemModel *model = view ? view->model() : nullptr;
    if (!model)
        return;

    QPrinter printer;
    printer.setColorMode(QPrinter::GrayScale);

    if (!fileName.isEmpty()) {
        printer.setCreator("SciDAVis");
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(fileName);
    } else {
        QPrintDialog printDialog(&printer);
        if (printDialog.exec() != QDialog::Accepted)
            return;
    }

    printer.setFullPage(true);
    QPainter p;
    if (!p.begin(&printer))
        return; // paint on printer
    p.setFont(font);

    const int margin = (int)((1 / 2.54) * printer.logicalDpiY()); // 1 cm margins
    const int bottom = printer.height() - margin;
    const int rows = model->rowCount();
    const int cols = model->columnCount();
    const int labelWidth = view->verticalHeader()->width();
    const int roomForColumns = qMax(20, printer.width() - 2 * margin - labelWidth);
    const int flags = Qt::AlignCenter | Qt::TextWrapAnywhere;
    const int pad = 2;

    int y = margin;

    //! One line of cells from \a x on, with the frame around each cell; returns its height.
    const auto rowHeight = [&](const QStringList &texts, const QVector<int> &widths) {
        int h = p.fontMetrics().height();
        for (int i = 0; i < texts.size(); ++i) {
            const QRect room(0, 0, qMax(1, widths[i] - 2 * pad), 1000000);
            h = qMax(h, p.boundingRect(room, flags, texts[i]).height());
        }
        return qMin(h, bottom - 2 * margin); // leaves room for the column labels
    };
    const auto drawRow = [&](int x, int h, const QStringList &texts, const QVector<int> &widths) {
        const int left = x;
        p.drawLine(x, y, x, y + h);
        for (int i = 0; i < texts.size(); ++i) {
            p.drawText(QRect(x + pad, y, qMax(1, widths[i] - 2 * pad), h), flags, texts[i]);
            x += widths[i];
            p.drawLine(x, y, x, y + h);
        }
        p.drawLine(left, y, x, y);
        p.drawLine(left, y + h, x, y + h);
        y += h;
    };

    int first = 0;
    do {
        // as many columns as fit beside each other
        QVector<int> widths;
        QStringList labels;
        int used = 0, end = first;
        for (; end < cols; ++end) {
            const int w = qMin(view->columnWidth(end), roomForColumns);
            if (end > first && used + w > roomForColumns)
                break;
            used += w;
            widths << w;
            labels << model->headerData(end, Qt::Horizontal).toString();
        }
        const int labelHeight = rowHeight(labels, widths);
        const QVector<int> rowWidths = QVector<int>{ labelWidth } + widths;

        if (first > 0) {
            printer.newPage();
            y = margin;
        }
        drawRow(margin + labelWidth, labelHeight, labels, widths);
        for (int row = 0; row < rows; ++row) {
            QStringList texts{ model->headerData(row, Qt::Vertical).toString() };
            for (int col = first; col < end; ++col)
                texts << cellText(row, col);
            const int h = rowHeight(texts, rowWidths);
            if (y + h > bottom) {
                printer.newPage();
                y = margin;
                drawRow(margin + labelWidth, labelHeight, labels, widths);
            }
            drawRow(margin, h, texts, rowWidths);
        }
        first = end;
    } while (first < cols);

    if (p.end() && !fileName.isEmpty())
        Plot::postProcessPdfCjkFonts(fileName);
}
