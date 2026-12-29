/***************************************************************************
    File                 : AsciiTableImportFilter.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2008-2009 Knut Franke
    Email (use @ for *)  : Knut.Franke*gmx.net
    Description          : Import an ASCII file as Table.

 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  This program is distributed in the hope that it will be useful,        *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of         *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the          *
 *  GNU General Public License for more details.                           *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/

#ifndef ASCII_TABLE_IMPORT_FILTER_H
#define ASCII_TABLE_IMPORT_FILTER_H

#include "core/AbstractImportFilter.h"
#include <QByteArray>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QVector>
#include <limits>

namespace future {
class Table;
}

//! Import an ASCII file as Table.
/**
 * This is a complete rewrite of equivalent functionality previously found in Table.
 *
 * Originally, this filter wasn't meant to handle conversion of ASCII text to other
 * data types. While it's conceptually elegant and flexible to import text data as
 * text columns, testing this in everyday usage revealed that, for the common use case
 * of importing lots of numeric data, having to convert imported tables to numeric
 * by hand is a bit of a nuisance. Therefore, AsciiTableImportFilter has an option
 * for converting all columns to Numeric. Importing non-numeric data is possible by
 * disabling this and (optionally) converting texts to other formats using Table's
 * type control tab.
 *
 * TODO: port options GUI from ImportTableDialog
 */
class AsciiTableImportFilter : public AbstractImportFilter
{
    Q_OBJECT

public:
    AsciiTableImportFilter()
        : d_ignored_lines(0),
          d_separator("\t"),
          d_first_row_names_columns(true),
          d_trim_whitespace(false),
          d_simplify_whitespace(false),
          d_convert_to_numeric(false),
          d_numeric_locale(QLocale::c()),
          d_encoding(dialogDefaultEncoding()),
          d_units_row(dialogDefaultUnitsRow()),
          d_keep_origin_short_names(defaultKeepOriginShortNames())
    {
    }
    virtual AbstractAspect *importAspect(QIODevice &input);
    virtual QStringList fileExtensions() const;
    virtual QString name() const { return QObject::tr("ASCII table"); }

    //! What the last import decided and what it left out (shown to the user after a drop import).
    struct ImportReport
    {
        QString encoding; //!< detected text encoding ("UTF-8", "Shift-JIS", ...)
        QString separator; //!< effective column separator ("\t", ",", ";", " ")
        int skippedLines = 0; //!< non-blank lines that were neither data nor header/unit rows
        int headerLines = 0; //!< header (name) and unit rows used for column metadata
        bool unitsRowDetected = false;
        int dataRows = 0;
        int columns = 0;
        int missingCells = 0; //!< empty / missing cells in numeric columns
        int nonNumericCells = 0; //!< stray non-numeric cells marked invalid in >=90% numeric columns
        int textColumns = 0; //!< columns that had to be imported as text
        int rasBlocks = 0; //!< number of *RAS_INT_START blocks (Rigaku .ras)
        int invalidChars = 0; //!< characters that could not be decoded with the chosen encoding
        QString preamble; //!< metadata lines above the data (kept as the table comment)
        int numberRowsLeftOut = 0; //!< rows of another table of numbers in the preamble
        QStringList notices; //!< English notices for scripts (app.import_csv)
        //! Non-empty when the file was refused because of its size (translated reason).
        QString refusal;
    };
    //! Text encoding / unit-row choice of the import dialog. New filters start with these
    //! values so that every import path (new worksheet, append, overwrite) honours the dialog.
    //! encoding: empty or "Auto", "UTF-8", "Shift-JIS", "UTF-16", "Latin-1";
    //! unitsRow: -1 = auto, 0 = no unit row, 1 = second line holds the units.
    static void setDialogImportDefaults(const QString &encoding, int unitsRow);
    static QString dialogDefaultEncoding();
    static int dialogDefaultUnitsRow();
    static bool defaultKeepOriginShortNames();

    //! Report of the most recent import done by this filter in this process.
    static ImportReport lastImportReport();
    //! Regression-test hook: replaces the size limits of a text import (a value <= 0 restores
    //! the built-in default). maxColumns: widest accepted line; outlierCells: cell count above
    //! which a width reached by only a few lines is refused; maxCells: absolute cell count.
    static void setImportSizeLimitsForTesting(int maxColumns, qint64 outlierCells,
                                              qint64 maxCells);
    //! Short human-readable summary of an ImportReport (translated).
    static QString describeImportReport(const ImportReport &report);
    //! Import for drag & drop: fixed defaults (independent of the last dialog settings),
    //! automatic separator/encoding detection and detection of a metadata preamble above the
    //! numeric block (instrument files such as .mpt/.dta/.asc).
    static future::Table *importDroppedTextData(const QByteArray &rawBytes,
                                                const QString &tableName,
                                                const QString &filePathHint,
                                                ImportReport *outReport = nullptr);
    //! True when the drop import would set metadata lines above the header / numeric block aside
    //! as a preamble (tensile tester and DSC exports, "; Instrument ..." headers, spectrometer
    //! .txt). Looks at the first lines of the file only. Shared with the JSON-RPC import, which
    //! then reads such a file as the GUI import does.
    static bool hasDataPreamble(const QByteArray &rawBytes, const QString &filePathHint,
                                const QString &encodingHint = QString());

    static QString decodeLabTextAuto(const QByteArray &rawBytes,
                                     const QString &encodingHint = QString());
    //! The name in the first cell of a header row written as a comment line (";2θ", "! 2θ").
    static QString withoutCommentSign(const QString &firstHeaderCell);
    //! What a comment line says: "# x,y" and "##x,y" (NETZSCH) -> "x,y". A JCAMP-DX record
    //! ("##XYPOINTS= (XY..XY)") keeps its second '#'.
    static QString commentText(const QString &commentLine);
    static void splitHeaderNameAndUnits(const QString &rawHeader, QString &outShortName,
                                        QString &outLongName, QString &outUnits);
    //! Unit-row test used by the 2-row [Name, Units] detection: true when `cell` (without
    //! surrounding "()" / "[]") looks like a physical unit ("MPa", "%", "mm/min", "J/(mol K)").
    //! `outCleaned` receives the cell without the brackets.
    static bool looksLikeUnitCell(const QString &cell, QString *outCleaned = nullptr);
    //! What a column holds from the first data row down: mostly numbers, texts, or nothing.
    enum class ColumnContent { Empty, Numbers, Texts };
    static ColumnContent columnContent(int numbers, int texts)
    {
        return numbers > 0 && numbers >= texts ? ColumnContent::Numbers
                                               : (texts > 0 ? ColumnContent::Texts
                                                            : ColumnContent::Empty);
    }
    //! What a row between the column names and the first full data row is. The one rule of all
    //! imports (text file, app.import_csv, paste, .xlsx): only a text above a column of numbers
    //! tells a unit / comment / name row from a data row. A row whose cells in the numeric
    //! columns are all blank or missing ("A1,,", "2024-01-01,N/A") is a record without values.
    struct RowBelowNames
    {
        enum Kind {
            Blank, //!< no cell is filled
            Data, //!< numbers, or labels / missing-value words only
            Mixed, //!< a number, and a text above a column of numbers
            Units, //!< every text above a column of numbers reads as a unit
            Text //!< other texts above a column of numbers (names, comments, unknown units)
        };
        Kind kind = Blank;
        bool knownUnits = false; //!< Units, and every one of them is in the unit dictionary
        bool anyKnownUnit = false; //!< at least one text above the numbers is in it
        bool labelled = false; //!< Text / Units with a non-unit text above a column of texts
        bool record = false; //!< Text whose label reads like the labels below ("A1" above "A2")
        bool inlineUnit = false; //!< a cell reads "name (unit)"
    };
    static RowBelowNames classifyRowBelowNames(const QStringList &cells,
                                               const QVector<bool> &isNumber,
                                               const QVector<ColumnContent> &below,
                                               const QVector<QStringList> &labelsBelow = {});
    //! Same text as one of the labels below, or a text with a number at the same place ("A1" /
    //! "A12", "2024-01-05" / "2024-01-06"). A name above its column ("Alloy" / "A") does not
    //! read like that.
    static bool readsLikeLabel(const QString &cell, const QStringList &labels);
    //! Rows of the data that are enough for `labelsBelow`, the cells of each column.
    static constexpr int kLabelRows = 64;
    //! Shared missing / Excel-error sentinel test ("", "-", "--", "---", "—", "nan", "na",
    //! "n/a", "n.d.", "nd", "null", "#n/a", "#div/0!", "#value!", "#ref!", "#name?", "#num!",
    //! "#null!", "#getting_data", "#spill!", "#calc!", case-insensitive).
    static bool isMissingDataToken(const QString &raw);
    //! Are both cells dates (with or without a time), or both times of day? The upper one is then
    //! data, not the name of a column.
    static bool areTimeStamps(const QString &first, const QString &second);
    //! Number of a cell as the text import reads it with the C locale: also full-width digits,
    //! point and signs ("２．５", "－３") and Fortran exponents ("1.0D+00", "2.5d-3").
    //! False for text and for values that are not finite. Shared with the JSON-RPC import.
    static bool parseNumberToken(const QString &trimmed, double &outValue);
    //! Number of a typed or pasted cell. The system locale without digit groups first, then the
    //! C locale, then digit groups ("1,234" -> 1234; never after a lone zero: "0,125" is 0.125),
    //! a decimal comma ("1,5") and parseNumberToken(). With `decimalComma` (see
    //! decimalCommaColumns()) the one ',' of the cell is always the decimal mark.
    static bool parseCellNumber(const QString &trimmed, double &outValue,
                                bool decimalComma = false);
    //! True for text whose first digits are zeros only before a separator ("0,125", "-0,250"):
    //! the separator cannot group digits.
    static bool isZeroBeforeSeparator(const QString &text);
    //! Columns of pasted cells whose ',' is the decimal mark although the locale uses '.':
    //! next to "0,125" or "2,5" the cell "1,250" is 1.25, not 1250.
    static QVector<bool> decimalCommaColumns(const QList<QStringList> &rows, int cols);
    //! Number with thousands separators: "1,010.5", or with `decimalComma` "1.010,5". The first
    //! group is not zero. `certain`: it cannot be a number with a decimal mark only ("1,010").
    static bool parseGroupedNumber(const QChar *ptr, int len, bool decimalComma, double &outValue,
                                   bool *certain = nullptr);
    //! Evidence for reading the "1,010" cells of an imported column as grouped numbers
    //! (groupedColumns()). Shared with the JSON-RPC import.
    struct GroupedNumbers
    {
        void add(const QChar *ptr, int len, bool decimalComma);
        int cells = 0;
        bool certain = false, refused = false, largeIntegers = false;
        int smallIntegers = 0;
        double largestSmall = 0.0; //!< largest size of the whole numbers below 1000
        double smallestGrouped = std::numeric_limits<double>::infinity();
        bool point = false; //!< a number with a decimal point (not with `decimalComma`)
        int refusedCells = 0; //!< cells with the group separator as the decimal mark
    };
    //! Are the "1,010" cells of each column grouped numbers? They are if a cell of the column
    //! shows the other mark as the decimal mark. Otherwise a cell with the group separator as the
    //! decimal mark ("0,5") rules it out, for a decimal point in every column of the file. Without
    //! one, numbers with a decimal point elsewhere tell (not in a ';' file, which has them for
    //! dates and sample numbers beside decimal commas), or whole numbers of a similar size:
    //! "850" beside "1,010", but not "1" beside "2,345".
    static QVector<bool> groupedColumns(const QVector<GroupedNumbers> &found, bool decimalComma,
                                        bool semicolons);
    //! Columns whose "1.096" cells are 1096 although the numbers are read with decimal points:
    //! at least two cells of the file are decimal commas, and the column shows it as above.
    //! `found` was filled without `decimalComma`, `foundPoint` with it.
    static QVector<bool> pointGroupedColumns(const QVector<GroupedNumbers> &found,
                                             const QVector<GroupedNumbers> &foundPoint);
    //! The same for pasted cells.
    static QVector<bool> pointGroupedColumns(const QList<QStringList> &rows, int cols);
    //! What a script is told about "1,010" cells left empty because their meaning is not clear.
    static QString undecidedGroupsNotice(const QString &column, int cells, const QString &example);
    //! True for a plain number that overflows a double ("1e400"): the import reads it as a
    //! missing value, like "inf". Shared with the JSON-RPC import.
    static bool isOverflowNumberToken(const QString &trimmed);
    //! Separator choice of the text import from sample lines (the non-empty, non-'#' lines at
    //! the top of the data): "\t", ",", ";" or " " (whitespace). Shared with the JSON-RPC import.
    static QString detectSeparator(const QStringList &sampleLines, const QString &filePathHint);
    //! True when the lines are ';'-separated with decimal commas ("0,5;1,5"), the case in which
    //! the text import reads numbers with the German locale.
    static bool looksLikeEuropeanDecimalComma(const QStringList &lines);
    //! '#'-row classifier of the text import: true when a record whose first cell starts with
    //! '#' is a comment ("# note", "#comment"), false for data ("#1, 520" specimen rows,
    //! "#N/A" missing values, and once data rows were seen "#A1, 520" identifiers).
    static bool isHashCommentRow(const QStringList &cells, const QVector<bool> &quoted,
                                 bool whitespaceDelim, bool tableHasMultipleCols,
                                 bool allowAlphaHashIds,
                                 const QLocale &numericLocale = QLocale::c());
    //! Synchrotron SPEC scan file (#S / #L / #N): one column group per scan, as the text import
    //! reads it. Returns nullptr when the text is not a SPEC file.
    static future::Table *importSpecTextData(const QString &decodedText, const QString &tableName,
                                             bool convertToNumeric = true,
                                             bool firstRowNamesColumns = true);
    //! Text import with automatic separator / encoding and preamble detection (no dialog).
    //! keepOriginShortNames: 1 = Origin naming (short names A, B, C...; the header becomes the
    //! Long Name), 0 = the header is the short name, -1 = the process-wide default
    //! (defaultKeepOriginShortNames()). The JSON-RPC import passes 0, so a script finds the
    //! columns under their header names in either UI style (R3E-02).
    static future::Table *importLabTextData(const QByteArray &rawBytes, const QString &tableName,
                                            const QString &filePathHint = QString(),
                                            const QString &separatorHint = QString(),
                                            const QString &encodingHint = QString(),
                                            int unitsRowHint = -1 /* -1=auto, 0=none, 1=row2 is units */,
                                            int keepOriginShortNames = -1);
    //! True for the text of a Bruker .uxd file with blocks of counts only (_COUNTS, _CPS), whose
    //! angles importLabTextData() calculates from _START and _STEPSIZE.
    static bool isUxdCountsText(const QString &text, const QString &filePath);
    static future::Table *importVaspTextData(const QByteArray &rawBytes, const QString &tableName,
                                             const QString &filePathHint = QString(),
                                             double *outFermiEV = nullptr);

    ACCESSOR(int, ignored_lines);
    Q_PROPERTY(int ignored_lines READ ignored_lines WRITE set_ignored_lines)

    QString separator() const
    {
        QString result = d_separator;
        return result.replace("\t", "\\t");
    }
    void set_separator(const QString &value)
    {
        d_separator = value;
        d_separator.replace("\\t", "\t");
    }
    Q_PROPERTY(QString separator READ separator WRITE set_separator);

    ACCESSOR(bool, first_row_names_columns);
    Q_PROPERTY(bool first_row_names_columns READ first_row_names_columns WRITE
                       set_first_row_names_columns)

    ACCESSOR(bool, keep_origin_short_names);
    Q_PROPERTY(bool keep_origin_short_names READ keep_origin_short_names WRITE
                       set_keep_origin_short_names)

    ACCESSOR(bool, trim_whitespace);
    Q_PROPERTY(bool trim_whitespace READ trim_whitespace WRITE set_trim_whitespace)

    ACCESSOR(bool, simplify_whitespace);
    Q_PROPERTY(bool simplify_whitespace READ simplify_whitespace WRITE set_simplify_whitespace)

    ACCESSOR(bool, convert_to_numeric);
    Q_PROPERTY(bool convert_to_numeric READ convert_to_numeric WRITE set_convert_to_numeric)

    ACCESSOR(QString, encoding);
    ACCESSOR(int, units_row);
    ACCESSOR(QString, file_path_hint);
    Q_PROPERTY(QString file_path_hint READ file_path_hint WRITE set_file_path_hint)

    ACCESSOR(QLocale, numeric_locale);
    Q_PROPERTY(QLocale numeric_locale READ numeric_locale WRITE set_numeric_locale)

private:
    int d_ignored_lines;
    QString d_separator;
    bool d_first_row_names_columns;
    bool d_trim_whitespace;
    bool d_simplify_whitespace;
    bool d_convert_to_numeric;
    QLocale d_numeric_locale;
    QString d_encoding;
    int d_units_row;
    QString d_file_path_hint;
    bool d_keep_origin_short_names;
};

#endif // ifndef ASCII_TABLE_IMPORT_FILTER_H
