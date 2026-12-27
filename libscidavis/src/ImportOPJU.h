/***************************************************************************
    File                 : ImportOPJU.h
    Project              : ToriGraph / SciDAVis
    Description          : Native Origin 2018+ Unicode ZIP-based (.opju) importer
 ***************************************************************************/

#ifndef IMPORTOPJU_H
#define IMPORTOPJU_H

#include <QString>
#include <QStringList>
#include <QVector>

class ApplicationWindow;
class Column;

//! Native importer for Origin 2018+ Unicode ZIP-based project files (.opju).
class ImportOPJU
{
public:
    struct ImportStats
    {
        int foldersImported = 0;
        int tablesImported = 0;
        int matricesImported = 0;
        int graphsImported = 0;
        int notesImported = 0;
        int datasetsSkipped = 0;
        int graphsSkipped = 0;
        int matricesSkipped = 0;
        bool isCpyuaContainer = false;
        QStringList warnings;
    };

    //! Import an .opju file into the given ApplicationWindow.
    //! Returns true on success; returns false and populates outError on failure.
    static bool importFile(ApplicationWindow *app, const QString &fileName,
                           QString *outError = nullptr);

    //! Import an .opju file with an explicit Windows code page (e.g. 932 = Shift-JIS; 0 = auto).
    static bool importFile(ApplicationWindow *app, const QString &fileName,
                           QString *outError, int codePage);

    //! Import an .opju file and optionally report imported object counts. `codePage` is the
    //! Windows code page (e.g. 932) for 8-bit text of CPYUA files; 0 = automatic detection.
    //! `codecName` is the encoding (e.g. "windows-1252") of texts that are not valid UTF-8.
    static bool importFile(ApplicationWindow *app, const QString &fileName,
                           QString *outError, ImportStats *outStats, int codePage = 0,
                           const QString &codecName = QString());

    //! The plot coordinate of an Origin date value (astronomical Julian day - 0.5, days starting at
    //! midnight): where a curve puts the DateTime cell holding that date, i.e. the astronomical
    //! Julian day of the wall-clock time read in the PC's zone (PlotCurve). Used for the from / to
    //! of imported date axes (.opj and .opju); in UTC it is originDate + 0.5.
    static double originDateToPlotCoordinate(double originDate);

    //! What the from / to of an imported Origin axis stand for: plain numbers, Origin date values
    //! (a Date or DateTime column / tick labels) or Origin time values (a Time column / tick
    //! labels: a fraction of a day, which the import writes as that time on 1970-01-01).
    enum class OriginAxisValueKind { Plain, Date, DateTime, Time };

    //! The plot coordinate of an Origin axis from / to of the given kind: where a curve puts the
    //! cell the import writes for that Origin value. Date / DateTime: originDateToPlotCoordinate;
    //! Time: the same for that time on 1970-01-01 (value + 2440587); Plain: the value. The one
    //! place .opj and .opju convert date and time axis ranges.
    static double originAxisValueToPlotCoordinate(double value, OriginAxisValueKind kind);

    //! Write the cells of a numeric / text column from row 0 with one command (one per cell took
    //! 0.6 ms each). Cells that are not finite / null strings, and the rows after the last given
    //! one, are empty.
    static void setImportedNumbers(Column *col, const QVector<double> &values);
    static void setImportedTexts(Column *col, const QStringList &texts);

    //! Fast magic-bytes probe: returns true if the file begins with a ZIP signature.
    static bool isZipOpjuFile(const QString &fileName);

    //! Fast magic-bytes probe: returns true if the file begins with Origin 2018+ CPYUA/CPYU header.
    static bool isCpyuaOpjuFile(const QString &fileName);

    //! Returns true if the file is a supported .opju container (either ZIP or Origin CPYUA).
    static bool isSupportedOpjuFile(const QString &fileName);
};

#endif // IMPORTOPJU_H
