/***************************************************************************
    File                 : SheetPrinter.h
    Project              : ToriGraph
    Description          : Prints a worksheet or matrix on paper or into a PDF file.
 ***************************************************************************/
#ifndef SHEET_PRINTER_H
#define SHEET_PRINTER_H

#include <QFont>
#include <QString>

#include <functional>

class QTableView;

namespace SheetPrinter {

//! Prints every row and column of \a view to the PDF \a fileName, or asks for a printer when the
//! name is empty. Columns that do not fit the page width continue on further pages; every page
//! repeats the column and row labels, and long cell text is wrapped.
void print(const QTableView *view, const QString &fileName, const QFont &font,
           const std::function<QString(int row, int col)> &cellText);

} // namespace SheetPrinter

#endif
