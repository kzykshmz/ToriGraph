/***************************************************************************
    File                 : Table.h
    Project              : SciDAVis
    Description          : Table worksheet class
    --------------------------------------------------------------------
    Copyright            : (C) 2006-2009 Tilman Benkert (thzs*gmx.net)
    Copyright            : (C) 2006-2009 Knut Franke (knut.franke*gmx.de)
    Copyright            : (C) 2006-2007 Ion Vasilief (ion_vasilief*yahoo.fr)
                           (replace * with @ in the email addresses)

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
#ifndef TABLE_H
#define TABLE_H

#include <QVarLengthArray>
#include <QDateTime>
#include <QHash>
#include <QMap>
#include <QPointer>

#include "Graph.h"
#include "MyWidget.h"
#include "ScriptingEnv.h"
#include "Script.h"
#include "future/table/future_Table.h"
#include "future/table/TableView.h"
#include "globals.h"

class QDialog;
class QLineEdit;
class QCheckBox;
class QLabel;
class QPushButton;
class ApplicationWindow;
class QMimeData;
struct CopiedCells;

/*!\brief MDI window providing a spreadsheet table with column logic.
 */
class Table : public TableView, public scripted
{
    Q_OBJECT

    friend class future::Table;

public:
    QPointer<future::Table> d_future_table;

    //! Extra options of the ASCII/CSV export (File > Export > ASCII).
    struct AsciiExportOptions
    {
        bool utf8Bom = false; //!< write a UTF-8 BOM (Excel then reads Japanese text correctly)
        bool longNameAndUnits = false; //!< header = Long Name row (+ Units row if any unit)
        //! For app.import_csv: dates and times in full, and texts that start with a comment sign
        //! quoted (their line would be skipped).
        bool forImport = false;
    };

  /*  enum ColType {
        Numeric = 0,
        Text = 1,
        Date = 2,
        Time = 3,
        Month = 4,
        Day = 5,
        DateTime = 6
    }; // TODO: remove this in favor of SciDAVis::columnMode*/

    Table(ScriptingEnv *env, const QString &fname, const QString &sep, int ignoredLines,
          bool renameCols, bool stripSpaces, bool simplifySpaces, bool convertToNumeric,
          QLocale numericFormat, const QString &label, QWidget *parent = 0, const char *name = 0,
          Qt::WindowFlags f = Qt::Widget);
    Table(ScriptingEnv *env, int r, int c, const QString &label, QWidget *parent = 0,
          const char *name = 0, Qt::WindowFlags f = Qt::Widget);
    ~Table() override;

    static void beginUndoRedoReplay();
    static void endUndoRedoReplay();
    static bool isUndoRedoReplaying();

    //! Rewrites the table references of `formula` (tablecol("old", ...), column__("old", ...),
    //! col("old/...") and the other path forms) from table `oldTableName` to `newTableName`.
    static QString rewriteTableRefsInFormula(const QString &formula, const QString &oldTableName,
                                             const QString &newTableName);
    //! Rewrites the references to column `oldCol` of table `targetTable` in a formula of table
    //! `formulaTable` to `newCol`. References are resolved like the formula dependency analysis:
    //! col("A") / col(A) / cell("A", i) name a column of `formulaTable`, col("T/A") and
    //! tablecol("T", "A") a column of table T; only references that resolve to `targetTable`'s
    //! column `oldCol` are changed.
    static QString rewriteColumnRefsInFormula(const QString &formula, const QString &formulaTable,
                                              const QString &targetTable, const QString &oldCol,
                                              const QString &newCol);
    //! Updates the formulas of every table of `app` that refer to table `oldTableName` so they
    //! refer to `newTableName`. Each changed formula goes through Column::setFormula (undoable).
    static void updateCrossTableFormulaReferences(ApplicationWindow *app,
                                                  const QString &oldTableName,
                                                  const QString &newTableName);

    //! While alive, renames of `table` and of its columns are not propagated to the graphs, the
    //! project explorer or the formula references (handleAspectDescriptionChange skips that
    //! part). Used where columns are re-pointed through temporary names (re-import, overwrite
    //! import: the columns are matched by name, so references must keep the names) and while a
    //! table is read from a project (the loader names it once, afterwards).
    class RenamePropagationBlocker
    {
    public:
        explicit RenamePropagationBlocker(Table *table);
        ~RenamePropagationBlocker();
        RenamePropagationBlocker(const RenamePropagationBlocker &) = delete;
        RenamePropagationBlocker &operator=(const RenamePropagationBlocker &) = delete;

    private:
        Table *d_table;
    };
    bool isRenamePropagationBlocked() const { return d_rename_propagation_blocked > 0; }
    //! While a project is read into \c app, no formula column is recalculated: the file holds the
    //! values, and the worksheets a formula refers to may not be there yet.
    class ProjectLoadBlocker
    {
    public:
        explicit ProjectLoadBlocker(ApplicationWindow *app);
        ~ProjectLoadBlocker();
        ProjectLoadBlocker(const ProjectLoadBlocker &) = delete;
        ProjectLoadBlocker &operator=(const ProjectLoadBlocker &) = delete;

    private:
        QPointer<QObject> d_app;
        QVariant d_previous;
    };
    //! Sets the error marks of the formula columns of \c tables, just read from a project, that
    //! refer to other worksheets (or stand beside such a column); the values stay as they are.
    static void markFormulaErrorsAfterLoad(const QList<Table *> &tables);
    //! Names of columns first .. first+count-1 (an empty entry for a missing column). Taken
    //! before columns are re-pointed through temporary names, for
    //! propagateRelabeledColumnNames().
    QStringList colNamesInRange(int first, int count) const;
    //! After columns were re-pointed through temporary names under a RenamePropagationBlocker
    //! (re-import, overwrite import): `oldNames[i]` is the name column `firstCol + i` had before.
    //! An old name that no column of the table carries any more was a real rename, so the
    //! references to it in the formulas of this and the other tables are rewritten to the new
    //! name at the same position, once, in the current macro (undone with the import). Names
    //! still in the table (swapped / reordered headers) are matched by name and kept; columns that
    //! were removed are not listed, so references to them are kept too. `namesBeforeImport` is
    //! every column name of the table before the import (taken before columns are removed or
    //! added): a new name in it is not a rename target ([A,B] -> [C,A] does not turn B into A),
    //! only names the import brought in are. Like a column rename, nothing is rewritten outside
    //! a macro or while Undo / Redo replays.
    void propagateRelabeledColumnNames(const QStringList &oldNames,
                                       const QStringList &namesBeforeImport, int firstCol = 0);
    //! Number of table renames propagated by handleAspectDescriptionChange so far (tests).
    static quint64 tableRenamePropagationCount();

    //! Sets the number of significant digits
    void setNumericPrecision(int prec);
    bool eventFilter(QObject *watched, QEvent *event) override;

    //! Return the window name
    virtual QString name() { return d_future_table ? d_future_table->name() : QString(); }
    //! Set the window name
    virtual void setName(const QString &s)
    {
        if (d_future_table)
            d_future_table->setName(s);
    }
    //! Return the window label
    virtual QString windowLabel() { return d_future_table ? d_future_table->comment() : QString(); }
    //! Set the window label
    virtual void setWindowLabel(const QString &s)
    {
        if (d_future_table)
            d_future_table->setComment(s);
        updateCaption();
    }
    //! Set the caption policy
    void setCaptionPolicy(CaptionPolicy policy)
    {
        if (d_future_table) {
            caption_policy = policy;
            updateCaption();
            switch (policy) {
            case Name:
                d_future_table->setCaptionSpec("%n");
                break;
            case Label:
                d_future_table->setCaptionSpec("%c");
                break;
            case Both:
                d_future_table->setCaptionSpec("%n%C{ - }%c");
                break;
            }
        }
    }
    //! Set the creation date
    virtual void setBirthDate(const QString &s)
    {
        birthdate = s;
        // The text has whole seconds only: re-reading the table's own creation time from it
        // (as the project reader does) would drop the milliseconds kept in creation_time.
        if (d_future_table && s != QLocale().toString(d_future_table->creationTime()))
            d_future_table->importV0x0001XXCreationTime(s);
    }

    TableModel *tableModel() const { return d_model; }

    void closeEvent(QCloseEvent *);
public slots:
    void copy(Table *m);
    int numRows();
    int numCols();
    int rowCount();
    int columnCount();
    void setNumRows(int rows);
    void setNumCols(int cols);
    void handleChange();
    void handleRowChange();
    void handleColumnChange(int, int);
    void handleColumnChange(int, int, int, int);
    void handleColumnsAboutToBeRemoved(int, int);
    void handleColumnsRemoved(int, int);

    //! Return column number 'index'
    Column *column(int index) const
    {
        return d_future_table ? d_future_table->column(index) : nullptr;
    }
    //! All columns, e.g. for a ScopedColumnFill
    QList<Column *> columns() const
    {
        QList<Column *> list;
        for (int c = 0; d_future_table && c < d_future_table->columnCount(); ++c)
            list.append(d_future_table->column(c));
        return list;
    }
    //! Return the column determined by the given name
    /**
     * This method should not be used unless absolutely necessary.
     * Columns should be addressed by their index.
     * This method is mainly meant to be used in scripts.
     */
    Column *column(const QString &name) const
    {
        return d_future_table ? d_future_table->column(name) : nullptr;
    }

public:
    using MyWidget::askOnCloseEvent;
    bool askOnCloseEvent() const { return askOnClose; }
    //! The formula columns of this table: (column index, a formula refers to another table).
    //! Cached until Column::formulaEpoch() changes, so the check for dependent formulas after
    //! each column write does not read every formula of every table again.
    const QVector<QPair<int, bool>> &formulaColumns();

public slots:

    //! Return the value of the cell as a double
    /**
     * A text that is no number ("n/a") gives NaN: as 0 it entered regressions, ROC curves and
     * plots as a measured value.
     * If one of the indices or the cell content is invalid, return 0.0. For the next non-bugfix
     * SciDAVis release, indication of failure should be done by returning NaN (wherever
     * applicable).
     * TODO: Make sure we don't rely on zero-on-failure, and document the resulting change in the
     * Python API.
     */
    double cell(int row, int col);
    //! The number of a cell with its full precision, not as it is displayed: NaN for an empty
    //! cell, a text that is no number, and date/time, month and day columns.
    double exactCellValue(int row, int col);
    //! The number a text cell stands for, for tools that calculate with text columns; false if
    //! it is none. "0,5" is a number only where ',' is the decimal mark (else a label "1,2").
    static bool numberInText(const QString &text, double &out);
    void setCell(int row, int col, double val);

    QString text(int row, int col);
    QStringList columnsList();
    QStringList colNames();
    QString colName(int col);
    QString colLabel(int col);
    int colIndex(const QString &name);

    SciDAVis::PlotDesignation colPlotDesignation(int col);
    void setColPlotDesignation(int col, SciDAVis::PlotDesignation d);
    void setPlotDesignation(SciDAVis::PlotDesignation pd);
    QList<int> plotDesignations();

    void setColName(int col, const QString &text);
    void setHeader(QStringList header);
    void importV0x0001XXHeader(QStringList header, bool keepUnderscores = false);
    void setText(int row, int col, const QString &text);

    void clearCell(int row, int col);

    void print();
    void print(const QString &fileName);
    void exportPDF(const QString &fileName);
    void customEvent(QEvent *e);

    //! \name Column Operations
    //@{
    void removeCol();
    void removeCol(const QStringList &list);
    void clearCol();
    void insertCol();
    void insertCols(int start, int count);
    void addCol(SciDAVis::PlotDesignation pd = SciDAVis::Y);
    //! addCol() for a button or menu: refuses, with a hint, what a project file cannot hold.
    void addColByUser(SciDAVis::PlotDesignation pd = SciDAVis::Y);
    void addColumns(int c);
    //@}

    int firstXCol();
    bool noXColumn();
    bool noYColumn();
    int colX(int col);
    int colY(int col);

    //! Set all column formulae.
    void setCommands(const QStringList &com);
    //! Set all column formulae.
    void setCommands(const QString &com);
    //! Set formula for column col.
    void setCommand(int col, const QString &com);
    //! Compute cells from the cell formulas
    bool recalculate(int col, bool only_selected_rows = true);
    //! Recalculate selected cells
    bool recalculate();

    //! \name Row Operations
    //@{
    void deleteSelectedRows();
    void insertRow();
    //@}

    //! Selection Operations
    //@{
    void cutSelection();
    void copySelection();
    void clearSelection();
    void pasteSelection();
    void pasteSelection(bool transposed);
    //! Paste tab/comma/semicolon/space separated text at the current cell (the single paste
    //! implementation used by Ctrl+V, Edit > Paste and the context menu). Returns false if
    //! nothing was pasted.
    //! \a separator, when given, is what stands between the cells (a tab in text copied in a
    //! spreadsheet program); otherwise it is looked for in the text.
    bool pasteText(const QString &text, bool transposed = false, QChar separator = QChar());
public:
    //! The separator of a clipboard that holds the cells of ToriGraph or of a spreadsheet program
    //! (a tab, also when the text holds none: a single column), else a null character.
    static QChar clipboardSeparator(const QMimeData *mime);
    //! How many leading lines of pasted text are comments ('#' lines) above the table. Lines that
    //! are rows are none: "#N/A" and the other error values of Excel, labels ("#1 10", "#2 20").
    //! \a sep is the separator, ' ' for text split at its blanks. Shared by the GUI paste and
    //! table.paste_tsv.
    static int pastedCommentLines(const QStringList &lines, const QString &sep);
    //! Whether pasted lines without tab, comma or ';' are split into columns at their blanks
    //! (R8X-02, R9P-01). They are, with splitPastedLineAtBlanks(), unless
    //!  - no line holds a number or a date/time: words or sentences ("hello world") stay one
    //!    cell per line;
    //!  - one to three leading lines, each holding a word (a token that is not a number, a
    //!    date/time or a missing value), stand above data lines of one token each: a title over
    //!    one column ("Stress (MPa)\n1\n2", "Sample 1\n1.2", "Al 7075\nMPa\n1.2"), as in
    //!    9db7c1e0 (R10Q-01). Lines of values only are data ("Time Load\n0 1\n1 2\n2" is
    //!    split, R11V-01);
    //!  - no line has two tokens (a copied date/time column, "2026-12-11 10:20:30.000", is one
    //!    token per line).
    //! Comments above the table (pastedCommentLines()) are not looked at; a '#' further down is a
    //! cell ("#1 100", R10Q-03). Blank lines are not looked at.
    //! Shared by the GUI paste and table.paste_tsv.
    static bool pastedLinesSplitAtBlanks(const QStringList &lines);
    //! The separator of pasted text: a tab, else ',', else ';' outside quoted cells, else ' '
    //! (the text is split at its blanks). The quotes are read while it is looked for by
    //! pastedQuoteOpensCell() with a null separator (any of tab, ',' and ';'). Shared by the GUI
    //! paste and splitPastedRecords() (R13Y-01).
    static QChar pastedSeparator(const QString &text);
    //! The records of pasted text (CR LF, CR and LF line breaks): a line break inside a quoted
    //! cell ("\"a\nb\" 1") belongs to the cell; quotes left open at the end of the text are
    //! ordinary characters, and so is a lone '"' (pastedQuoteOpensCell(): the ditto mark,
    //! "A 1\n\" 2\n\" 3" is three records, R11V-02). The quotes are read by the rule of sep
    //! (' ': split at blanks); a null sep is pastedSeparator() of the text. Shared by the GUI
    //! paste and table.paste_tsv (R10Q-03).
    static QStringList splitPastedRecords(const QString &text, QChar sep = QChar());
    //! The cells of one pasted line split at its blanks (any Unicode white space: the
    //! full-width space U+3000 and the no-break space included, R9P-02). A date followed by a
    //! clock time ("2026-12-11 10:20:30.000", "2026/12/11 10:20 PM", "2024/01/02 (Tue) 10:00")
    //! stays one cell, so "2026-12-11 10:20:30.000 5" gives two cells. A token in double quotes
    //! ("\"a b\"") is one cell; its quotes are kept for the caller to remove.
    static QStringList splitPastedLineAtBlanks(const QString &line);
    //! Whether the '"' at index i of pasted text, at the start of a cell, opens a quoted cell,
    //! by the rule of the separator sep (R13Y-01):
    //!  - tab, ',', ';' or another character: as in 9db7c1e0 (RFC 4180), unless the separator
    //!    follows the '"' (a quoted ',' or ';' that closes on the same line aside:
    //!    "x,\",\",y") or no closing quote ends a cell after it (the first '"' after it,
    //!    followed by blanks and the separator, a line break or the end of the text). When
    //!    only blanks follow the '"' up to the end of its line or to a separator, a closing
    //!    quote at the start of a line or, over a line break, right after a separator, or one
    //!    that a separator on a later line comes before and no separator follows, also makes
    //!    it a value (R14K-01, R14K-02). Such a
    //!    '"' is a value of its own, the ditto mark ("x\ty\n\"\t3", "A,1\n\",2\n\",3",
    //!    "1\t\"\n2\t\"", "B\t\"\nC\t6\""), and two of them must not join the lines between them
    //!    into one cell (R11V-02); a cell whose text ends with a line break ("\"abc\n\"\t1")
    //!    stays one cell;
    //!  - a null sep (the separator is being looked for, pastedSeparator()): any of tab, ','
    //!    and ';' is the separator, and a blank after the closing quote also ends the cell;
    //!  - ' ' (text split at its blanks): a '"' that a blank or a line break follows is the
    //!    ditto mark ("A 1\n\" 2\n\" 3", "\" 1 \" 2") unless a closing quote on the line
    //!    ends a cell ("\" a b\" 1", "\" a\"", R12Z-01).
    //! Shared by the GUI paste and table.paste_tsv.
    static bool pastedQuoteOpensCell(const QString &s, int i, QChar sep);

public slots:
    //! Fill the rest of the selection with the values of its first row (Ctrl+D).
    void fillSelectionDown();
    //! Find (Ctrl+F) / Find and Replace (Ctrl+H) in the cells of this worksheet.
    void showFindReplaceDialog(bool replace);
    //! Select the next cell after the current one whose text contains `what` (wraps around).
    bool findNextCell(const QString &what, bool matchCase, bool wholeCell);
    //! Replace `what` by `with` in all cells (or only the selected cells); returns the count.
    int replaceAllCells(const QString &what, const QString &with, bool matchCase,
                        bool wholeCell, bool selectionOnly);
    //! Column indices whose formula failed or is circular in the last automatic recalculation.
    QList<int> formulaErrorColumns() const;
    //! True when an original ASCII or Excel source file is recorded for re-import.
    Q_INVOKABLE bool hasImportSource() const;
    //! False when a file-backed Table constructor or importASCII() failed to read/parse data.
    Q_INVOKABLE bool importSucceeded() const { return !d_import_failed && d_future_table != nullptr; }
    QString lastImportError() const { return d_last_import_error; }
    void selectAllTable();
    void deselect();
    void clear();
    //@}

public slots:
    bool reimportFromSource();
    void copySelectionWithHeaders();

    void init();
    QStringList selectedColumns();
    QStringList selectedYColumns();
    QStringList selectedErrColumns();
    QMap<int, QString> selectedYLabels();
    QStringList drawableColumnSelection();
    QStringList YColumns();
    int selectedColsNumber();

    int columnWidth(int col);
    void setColWidths(const QStringList &widths);

    int numSelectedRows();
    //! The rows with data between the selected rows that are not selected themselves, e.g.
    //! "5-10, 13"; empty if the selection is one block of rows.
    QString unselectedRowsBetween();

    SciDAVis::ColumnMode columnType(int col);

    QList<SciDAVis::ColumnMode> columnTypes();
    void setColumnTypes(QList<SciDAVis::ColumnMode> ctl);
    void setColumnTypes(const QStringList &ctl);
    void setColumnType(int col, SciDAVis::ColumnMode mode);

    QString columnFormat(int col);
    void columnNumericFormat(int col = -1);
    void showColMenu(int col = -1);

    void importASCII(const QString &fname, const QString &sep, int ignoredLines, bool renameCols,
                     bool stripSpaces, bool simplifySpaces, bool newTable);
    bool exportASCII(const QString &fname, const QString &separator, bool withLabels = false,
                     bool exportSelection = false);
    bool exportASCII(const QString &fname, const QString &separator, bool withLabels,
                     bool exportSelection, const AsciiExportOptions &options);
    //! Quotes one CSV/ASCII field for writing with  separator (RFC 4180 style). A field is
    //! quoted when it contains the separator, any non-blank character of the separator (with
    //! ", " a cell "Al,Zn" must still be quoted), a double quote or a line break, and when it is
    //! empty between blanks.
    static QString quoteCsvField(const QString &field, const QString &separator);
    //! The same for the first field of a line, which is also quoted when the import would take
    //! the line for a comment ("#A"; between blanks also ";A" and "!A").
    static QString quoteFirstCsvField(const QString &field, const QString &separator);
    //! What an empty cell of a numeric column is written as: nothing, but "nan" (a missing value
    //! of the import) when blanks separate the columns.
    static QString emptyNumericCsvField(const QString &separator);
    //! Error message of the last failed exportASCII() call (empty after success).
    QString lastExportError() const { return d_last_export_error; }

    //! \name Saving and Restoring
    //@{
    virtual QString saveToString(const QString &geometry);
    void saveToDevice(QIODevice *device, const QString &geometry);
    QString saveHeader();
    QString saveComments();
    QString saveCommands();
    QString saveColumnWidths();
    QString saveColumnTypes();
    //! Number / date formats and label columns for a template file
    QString saveColumnFormats();
    //@}

    void setBackgroundColor(const QColor &col);
    void setTextColor(const QColor &col);
    void setHeaderColor(const QColor &col);
    void setTextFont(const QFont &fnt);
    void setHeaderFont(const QFont &fnt);

    int verticalHeaderWidth();

    QString colComment(int col);
    void setColComment(int col, const QString &s);
    QStringList colComments();
    void setColComments(const QStringList &lst);
    bool commentsEnabled();

    //! OriginPro Column Metadata Convenience Helpers (Long Name & Units)
    QString colLongName(int col) const;
    void setColLongName(int col, const QString &s);
    QString colUnits(int col) const;
    void setColUnits(int col, const QString &s);

    //! Live Worksheet F(x)= Formula Auto-Recalculation
    void setAutoRecalcFormulas(bool on);
    bool autoRecalcFormulas() const;
    //! The sheet holds column formulas imported from Origin (LabTalk) together with the values
    //! the file stored. Switching the recalculation mode to Auto leaves automatic recalculation
    //! of such a sheet off (evaluating the formulas would empty the columns ToriGraph cannot
    //! parse); a manual recalculation still evaluates them. Saved with the project.
    bool originFormulasPending() const;
    void setOriginFormulasPending(bool on);
    //! Evaluates only the formula columns `cols` of this worksheet, in dependency order and
    //! regardless of the recalculation mode. The dependency graph spans the formulas of every
    //! worksheet (manual ones included), so circular references -- also across worksheets -- get
    //! a formula error and keep their values; no other column or worksheet is evaluated.
    //! Returns true if any value changed.
    bool recalculateFormulaColumnsChecked(const QVector<int> &cols);
    //! Whether setting the formula of column `col` for all rows, with no other worksheets than
    //! `available` at hand, gives the values the column has now. False for a column without a
    //! formula, with typed-in values, with values that are out of date (manual recalculation), and
    //! for a formula that reads another worksheet.
    bool formulaGivesValues(int col, const QVector<Table *> &available);

    //! OriginPro-style Column Properties Dialog (Short Name, Long Name, Units, Designation, Comments, F(x)=)
    void showColumnPropertiesDialog(int col = -1);

    //! Assign conservative X / Y / yErr plot designations to imported columns based on headers & types.
    static void assignImportedPlotDesignations(QList<Column *> &cols,
                                               const QVector<bool> &colIsNumeric);

    QString saveAsTemplate(const QString &geometryInfo);
    void restore(const QStringList &lst);

signals:
    void changedColHeader(const QString &, const QString &);
    void aboutToRemoveCol(const QString &);
    void removedCol(const QString &);
    void modifiedData(Table *, const QString &);
    void resizedTable(QWidget *);
    void showContextMenu(bool selection);

protected slots:
    void applyFormula();
    void addFunction();
    void addReference();
    void updateFunctionDoc();
    void handleAspectDescriptionChange(const AbstractAspect *aspect);
    void handleAspectDescriptionAboutToChange(const AbstractAspect *aspect);
    void syncAutoRecalcFromFuture(bool on);

private:
    //! Puts the cells of a paste into the worksheet at the current cell. \a copied holds the same
    //! cells (before transposing) when they were copied in ToriGraph.
    bool pasteGrid(QList<QStringList> grid, bool transposed, const CopiedCells *copied = nullptr);
    void scheduleOrRunDependentRecalc(int changedFirstCol, int changedCount);
    void autoRecalculateDependentColumns(int changedFirstCol, int changedCount);
    bool recalculateColumnInternal(int col, bool only_selected_rows, bool silentErrors,
                                   QString *errorOut = nullptr,
                                   QList<Interval<int>> *failedRows = nullptr);
    //! Evaluate the formula columns `fCols` in dependency order, marking failed and circular
    //! columns. Returns true if any value changed.
    bool recalculateFormulaColumnsOrdered(const QVector<int> &fCols);
    bool evaluateCrossTableDag(const QVector<int> &localEvalCols, bool includeProjectTables);
    void setColumnFormulaError(int col, const QString &message);
    void reportFormulaErrorsToUser(int focusCol = -1) const;

    QHash<const AbstractAspect *, QString> d_stored_column_labels;
    //! Table name stored on aspectDescriptionAboutToChange, compared with the new name in
    //! handleAspectDescriptionChange (rename, undo and redo of a rename).
    QString d_stored_table_name;
    bool d_has_stored_table_name = false;
    int d_rename_propagation_blocked = 0;
    bool d_auto_recalc_formulas = true;
    bool d_in_auto_recalc = false;
    bool d_pending_unwrapped_recalc = false;
    int d_pending_recalc_first_col = -1;
    int d_pending_recalc_col_count = 0;
    QVector<QPair<int, bool>> d_formula_columns;
    quint64 d_formula_columns_epoch = 0; // 0: never scanned
    const void *d_formula_columns_source = nullptr;
    QString d_last_export_error;
    bool d_import_failed = false;
    QString d_last_import_error;
    QPointer<QDialog> d_find_replace_dialog;
    QPointer<QLineEdit> d_fr_find_edit;
    QPointer<QLabel> d_fr_replace_label;
    QPointer<QLineEdit> d_fr_replace_edit;
    QPointer<QCheckBox> d_fr_case_box;
    QPointer<QCheckBox> d_fr_whole_box;
    QPointer<QCheckBox> d_fr_sel_box;
    QPointer<QLabel> d_fr_status_label;
    QPointer<QPushButton> d_fr_replace_one_btn;
    QPointer<QPushButton> d_fr_replace_all_btn;
};

#endif
