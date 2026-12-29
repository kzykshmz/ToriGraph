/***************************************************************************
    File                 : Table.cpp
    Project              : SciDAVis
    Description          : Aspect providing a spreadsheet table with column logic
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
#include "table/future_Table.h"
#include "core/Project.h"
#include "lib/ActionManager.h"
#include <QItemSelectionModel>
#include <QTime>
#include <QtGlobal>
#include <QHBoxLayout>
#include <QShortcut>
#include <QApplication>
#include <QContextMenuEvent>
#include <climits> // for RAND_MAX
#include <cmath>
#include <limits>
#include <QMenu>
#include <QItemSelection>
#include <QModelIndex>
#include <QModelIndexList>
#include <QInputDialog>
#include <QMapIterator>
#include <QDialog>
#include <QMenuBar>
#include <QClipboard>
#include <QThread>
#include <QToolBar>
#include <QFile>
#include <QSaveFile>
#include <QtDebug>
#include <QMimeData>
#include <QMdiSubWindow>
#include <QStyle>
#include <QColor>
#include <QHash>
#include <QUndoCommand>
#include <QUndoStack>
#include <functional>
#include <qwt_plot.h>
#include "ApplicationWindow.h"
#include "MultiLayer.h"
#include "Graph.h"
#include "Table.h"
#include "CopiedCells.h"
#include "I18nJapanese.h"
#include "MuParserScript.h"
#include "IconLoader.h"
#include "MenuDisposal.h"
#include "ModernUiTheme.h"
#include "SafeModalDialog.h"
#include <algorithm>
#include <memory>
#include <QUndoCommand>
#include <mutex>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
#include <QRandomGenerator>
#endif

#include "table/AsciiTableImportFilter.h"
#include "table/TableModel.h"
#include "table/TableView.h"
#include "table/tablecommands.h"
#include "table/future_SortDialog.h"
#include "core/column/Column.h"
#include "core/AbstractFilter.h"
#include "core/datatypes/String2DoubleFilter.h"
#include "core/datatypes/Double2StringFilter.h"
#include "core/datatypes/DateTime2StringFilter.h"
#include "core/datatypes/String2DayOfWeekFilter.h"
#include "core/datatypes/String2MonthFilter.h"
#include "core/datatypes/Double2DateTimeFilter.h"
#include "core/datatypes/Double2MonthFilter.h"
#include "core/datatypes/Double2DayOfWeekFilter.h"
#include "core/datatypes/String2DateTimeFilter.h"
#include "core/datatypes/DateTime2DoubleFilter.h"
#include "core/datatypes/SimpleCopyThroughFilter.h"
#include "TeXTableExportDialog.h"
#include "TeXTableSettings.h"

#include "ui_DimensionsDialog.h"
#include <QEvent>
#include <QPointer>
#include <QVector>
#include <functional>

#define WAIT_CURSOR QApplication::setOverrideCursor(QCursor(Qt::WaitCursor))
#define RESET_CURSOR QApplication::restoreOverrideCursor()

namespace future {

namespace {
class TableLangChangeFilter : public QObject
{
public:
    std::function<void()> onLanguageChange;
    QPointer<QObject> viewObj;
    QVector<QPointer<QMenu>> watchedMenus;
    QVector<QPointer<QMenu>> projectTitleMenus;
    QVector<QPointer<QMenu>> setAsSubmenus;
    QVector<QPointer<QMenu>> fillSubmenus;

    explicit TableLangChangeFilter(QObject *parent) : QObject(parent)
    {
        setObjectName(QStringLiteral("_tg_table_lang_flt"));
    }

    void watchMenu(QMenu *menu)
    {
        if (!menu)
            return;
        if (!watchedMenus.contains(menu)) {
            watchedMenus.append(menu);
            menu->removeEventFilter(this);
            menu->installEventFilter(this);
        }
        prune();
    }

    void trackProjectTitleMenu(QMenu *menu)
    {
        watchMenu(menu);
        if (menu && !projectTitleMenus.contains(menu))
            projectTitleMenus.append(menu);
        prune();
    }

    void trackSetAsSubmenu(QMenu *menu)
    {
        if (menu && !setAsSubmenus.contains(menu))
            setAsSubmenus.append(menu);
        prune();
    }

    void trackFillSubmenu(QMenu *menu)
    {
        if (menu && !fillSubmenus.contains(menu))
            fillSubmenus.append(menu);
        prune();
    }

    void retranslateTrackedMenus()
    {
        prune();
        for (const QPointer<QMenu> &pm : projectTitleMenus) {
            if (pm && pm->objectName() != QLatin1String("OriginMenu_Worksheet")
                && pm->objectName() != QLatin1String("OriginMenu_Column")) {
                pm->setTitle(Table::tr("&Table"));
            }
        }
        const QString setAsTitle = Table::tr("S&et Column(s) As");
        for (const QPointer<QMenu> &sm : setAsSubmenus) {
            if (sm) {
                sm->setTitle(setAsTitle);
                if (QAction *ma = sm->menuAction())
                    ma->setText(setAsTitle);
            }
        }
        const QString fillTitle = Table::tr("Fi&ll Selection with");
        for (const QPointer<QMenu> &fm : fillSubmenus) {
            if (fm) {
                fm->setTitle(fillTitle);
                if (QAction *ma = fm->menuAction())
                    ma->setText(fillTitle);
            }
        }
        QSet<QMenu *> visited;
        for (const QPointer<QMenu> &wm : watchedMenus) {
            if (wm)
                MenuDisposal::refreshMenuGeometry(wm.data(), nullptr, &visited);
        }
        for (const QPointer<QMenu> &pm : projectTitleMenus) {
            if (pm)
                MenuDisposal::refreshMenuGeometry(pm.data(), nullptr, &visited);
        }
        for (const QPointer<QMenu> &sm : setAsSubmenus) {
            if (sm)
                MenuDisposal::refreshMenuGeometry(sm.data(), nullptr, &visited);
        }
        for (const QPointer<QMenu> &fm : fillSubmenus) {
            if (fm)
                MenuDisposal::refreshMenuGeometry(fm.data(), nullptr, &visited);
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event && event->type() == QEvent::LanguageChange && onLanguageChange) {
            bool match = (watched == parent() || (viewObj && watched == viewObj.data()));
            if (!match) {
                for (const QPointer<QMenu> &wm : watchedMenus) {
                    if (wm && watched == wm.data()) {
                        match = true;
                        break;
                    }
                }
            }
            if (match)
                onLanguageChange();
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void prune()
    {
        auto pruneList = [](QVector<QPointer<QMenu>> &vec) {
            for (int i = vec.size() - 1; i >= 0; --i) {
                if (vec.at(i).isNull())
                    vec.remove(i);
            }
        };
        pruneList(watchedMenus);
        pruneList(projectTitleMenus);
        pruneList(setAsSubmenus);
        pruneList(fillSubmenus);
    }
};

TableLangChangeFilter *ensureTableLangFilter(Table *tbl)
{
    auto *flt = tbl->findChild<TableLangChangeFilter *>(QStringLiteral("_tg_table_lang_flt"),
                                                        Qt::FindDirectChildrenOnly);
    if (!flt) {
        flt = new TableLangChangeFilter(tbl);
        QPointer<Table> self(tbl);
        flt->onLanguageChange = [self]() {
            if (self)
                self->retranslateStrings();
        };
        tbl->installEventFilter(flt);
    }
    return flt;
}

void registerTableFutureTranslations()
{
    static std::once_flag s_once;
    std::call_once(s_once, []() {
        auto reg = [](const char *en, const char *ja) {
            ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                      QString::fromUtf8(ja));
        };
        reg("Copy with &Headers", "ヘッダを含めてコピー(&H)");
        reg("Fill &Down", "下へフィル(&D)");
        reg("&Find and Replace...", "検索と置換(&F)...");
        reg("Re-&import from Source", "元ファイルから再読込(&I)");
    });
}

QString quoteTsvCell(const QString &raw)
{
    const bool needsQuotes = raw.contains(QLatin1Char('\t')) || raw.contains(QLatin1Char('\n'))
            || raw.contains(QLatin1Char('\r')) || raw.contains(QLatin1Char('"'));
    if (!needsQuotes)
        return raw;
    QString esc = raw;
    esc.replace(QLatin1Char('"'), QLatin1String("\"\""));
    return QLatin1Char('"') + esc + QLatin1Char('"');
}

//! Number format for copying a cell at full precision. The decimal format with 16 decimals
//! would copy small values as zero (1.2e-20 -> "0.0000000000000000"), so it is copied in 'g'.
char copyNumberFormat(char displayFormat)
{
    return displayFormat == 'f' ? 'g' : displayFormat;
}
} // anonymous namespace

bool Table::d_default_comment_visibility = true;
int Table::default_column_width = 120;

// TODO: move all selection related stuff to the primary view ?

QString Table::originColumnLetter(int zeroBasedIndex)
{
    if (zeroBasedIndex < 0)
        zeroBasedIndex = 0;
    QString out;
    int idx = zeroBasedIndex;
    do {
        out.prepend(QChar('A' + (idx % 26)));
        idx = idx / 26 - 1;
    } while (idx >= 0);
    return out;
}

QString Table::migrateLegacyLogToLn(const QString &formula)
{
    if (formula.isEmpty() || !formula.contains(QLatin1String("log")))
        return formula;

    QString out;
    out.reserve(formula.size());
    const int n = formula.size();
    int i = 0;
    while (i < n) {
        const QChar c = formula.at(i);
        if (c == QLatin1Char('"')) {
            const int start = i++;
            while (i < n) {
                if (formula.at(i) == QLatin1Char('\\') && i + 1 < n) {
                    i += 2;
                    continue;
                }
                if (formula.at(i++) == QLatin1Char('"'))
                    break;
            }
            out.append(formula.midRef(start, i - start));
            continue;
        }
        if (c == QLatin1Char('#')) {
            const int start = i;
            while (i < n && formula.at(i) != QLatin1Char('\n'))
                ++i;
            out.append(formula.midRef(start, i - start));
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i++;
            while (i < n && (formula.at(i).isLetterOrNumber() || formula.at(i) == QLatin1Char('_')))
                ++i;
            const QString ident = formula.mid(start, i - start);
            int look = i;
            while (look < n && formula.at(look).isSpace())
                ++look;
            if (ident == QLatin1String("log") && look < n && formula.at(look) == QLatin1Char('('))
                out.append(QLatin1String("ln"));
            else
                out.append(ident);
            continue;
        }
        out.append(c);
        ++i;
    }
    return out;
}

bool Table::migrateLegacyUserFunctionsInSettings(QSettings &settings)
{
    static const char *const kUserFunctionKeys[] = {
        "FitFunctions",
        "SurfaceFunctions",
        "xFunctions",
        "yFunctions",
        "rFunctions",
        "thetaFunctions",
    };

    settings.beginGroup(QStringLiteral("UserFunctions"));
    if (settings.value(QStringLiteral("FormulaLogBase"), 0).toInt() >= 10) {
        settings.endGroup();
        return false;
    }

    bool anyChanged = false;
    for (const char *rawKey : kUserFunctionKeys) {
        const QString key = QString::fromLatin1(rawKey);
        if (!settings.contains(key))
            continue;
        const QStringList entries = settings.value(key).toStringList();
        if (entries.isEmpty())
            continue;

        QStringList updated;
        updated.reserve(entries.size());
        bool keyChanged = false;
        for (const QString &entry : entries) {
            QString migratedEntry = entry;
            if (key == QLatin1String("FitFunctions")) {
                const int eqPos = entry.indexOf(QLatin1Char('='));
                if (eqPos >= 0) {
                    const QString rhs = entry.mid(eqPos + 1);
                    const QString migratedRhs = migrateLegacyLogToLn(rhs);
                    if (migratedRhs != rhs)
                        migratedEntry = entry.left(eqPos + 1) + migratedRhs;
                } else {
                    migratedEntry = migrateLegacyLogToLn(entry);
                }
            } else {
                migratedEntry = migrateLegacyLogToLn(entry);
            }
            if (migratedEntry != entry)
                keyChanged = true;
            updated.append(migratedEntry);
        }
        if (keyChanged) {
            settings.setValue(key, updated);
            anyChanged = true;
        }
    }

    settings.setValue(QStringLiteral("FormulaLogBase"), 10);
    settings.endGroup();
    return anyChanged;
}

QString Table::migrateLegacyCellArgs(const QString &formula)
{
    if (formula.isEmpty() || !formula.contains(QLatin1String("cell")))
        return formula;

    QString out;
    out.reserve(formula.size());
    const int n = formula.size();
    int i = 0;
    while (i < n) {
        const QChar c = formula.at(i);
        if (c == QLatin1Char('"')) {
            const int start = i++;
            while (i < n) {
                if (formula.at(i) == QLatin1Char('\\') && i + 1 < n) {
                    i += 2;
                    continue;
                }
                if (formula.at(i++) == QLatin1Char('"'))
                    break;
            }
            out.append(formula.midRef(start, i - start));
            continue;
        }
        if (c == QLatin1Char('#')) {
            const int start = i;
            while (i < n && formula.at(i) != QLatin1Char('\n'))
                ++i;
            out.append(formula.midRef(start, i - start));
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i++;
            while (i < n && (formula.at(i).isLetterOrNumber() || formula.at(i) == QLatin1Char('_')))
                ++i;
            const QString ident = formula.mid(start, i - start);
            int look = i;
            while (look < n && formula.at(look).isSpace())
                ++look;
            if (ident == QLatin1String("cell") && look < n && formula.at(look) == QLatin1Char('(')) {
                QStringList args;
                QString cur;
                int depth = 1;
                int pos = look + 1;
                int closePos = -1;
                while (pos < n && depth > 0) {
                    const QChar ch = formula.at(pos);
                    if (ch == QLatin1Char('"')) {
                        const int sStart = pos++;
                        while (pos < n) {
                            if (formula.at(pos) == QLatin1Char('\\') && pos + 1 < n) {
                                pos += 2;
                                continue;
                            }
                            if (formula.at(pos++) == QLatin1Char('"'))
                                break;
                        }
                        cur.append(formula.midRef(sStart, pos - sStart));
                        continue;
                    }
                    if (ch == QLatin1Char('(')) {
                        ++depth;
                        cur.append(ch);
                    } else if (ch == QLatin1Char(')')) {
                        --depth;
                        if (depth == 0) {
                            closePos = pos;
                            break;
                        }
                        cur.append(ch);
                    } else if (ch == QLatin1Char(',') && depth == 1) {
                        args.append(cur);
                        cur.clear();
                    } else {
                        cur.append(ch);
                    }
                    ++pos;
                }
                if (closePos >= 0) {
                    args.append(cur);
                    if (args.size() == 2) {
                        const QString arg0 = args.at(0).trimmed();
                        const QString arg1 = args.at(1).trimmed();
                        if (arg0.startsWith(QLatin1Char('"'))) {
                            out.append(QStringLiteral("cell(") + arg0 + QStringLiteral(", ")
                                       + migrateLegacyCellArgs(arg1) + QLatin1Char(')'));
                        } else {
                            out.append(QStringLiteral("cell(") + migrateLegacyCellArgs(arg1)
                                       + QStringLiteral(", ") + migrateLegacyCellArgs(arg0)
                                       + QLatin1Char(')'));
                        }
                        i = closePos + 1;
                        continue;
                    }
                }
            }
            out.append(ident);
            continue;
        }
        out.append(c);
        ++i;
    }
    return out;
}

#ifndef LEGACY_CODE_0_2_x
Table::Table(AbstractScriptingEngine *engine, int rows, int columns, const QString &name)
    : AbstractPart(name), d_plot_menu(0), scripted(engine), d_table_private(*this)
#else
Table::Table(int rows, int columns, const QString &name)
    : AbstractPart(name), d_plot_menu(0), d_table_private(*this)
#endif
{
    // A-01: Default new-table column short names are A, B, C... across UI modes,
    // while preserving legacy explicit 4-arg API calls (newTable(r, c, name, legend))
    // when not in Origin mode.
    const bool originStyle = qApp && qApp->property("_tg_origin_pro_ui_style").toBool();
    const bool legacyExplicitApi = !originStyle && !name.isEmpty();
    QList<Column *> cols;
    for (int i = 0; i < columns; i++) {
        const QString colName = legacyExplicitApi ? QString::number(i + 1) : originColumnLetter(i);
        Column *new_col = new Column(colName, SciDAVis::ColumnMode::Numeric);
        new_col->setPlotDesignation(i == 0 ? SciDAVis::X : SciDAVis::Y);
        cols << new_col;
    }
    appendColumns(cols);
    setRowCount(rows);

    d_view = NULL;
    createActions();
    connectActions();
}

#ifndef LEGACY_CODE_0_2_x
Table::Table() : AbstractPart("temp"), scripted(0)
#else
Table::Table() : AbstractPart("temp"), d_table_private(*this)
#endif
{
    d_view = NULL;
    createActions();
}

Table::~Table()
{
    if (d_view && !d_view->parentWidget()) {
        TableView *detachedView = d_view.data();
        d_view.clear();
        detachedView->hide();
        delete detachedView;
    }
}

Column *Table::column(int index) const
{
    return d_table_private.column(index);
}

Column *Table::currentColumn() const
{
    return d_table_private.currentColumn();
}

bool Table::setCurrentColumn(int index)
{
    return d_table_private.setCurrentColumn(index);
}

Column *Table::column(const QString &name, bool legacy_kludge) const
{
    // Pass 1: exact column name match always wins (prevents "col_1" matching "1")
    for (int i = 0; i < columnCount(); i++) {
        Column *col = d_table_private.column(i);
        if (col && col->name() == name)
            return col;
    }

    // Pass 2: legacy "TableName_ColName" prefix stripping only when no exact match exists
    if (legacy_kludge) {
        if (!this->name().isEmpty() && name.startsWith(this->name() + QLatin1Char('_'))) {
            const QString prefixStripped = name.mid(this->name().length() + 1);
            for (int i = 0; i < columnCount(); i++) {
                Column *col = d_table_private.column(i);
                if (col && col->name() == prefixStripped)
                    return col;
            }
            bool okPos = false;
            const int oneBased = prefixStripped.toInt(&okPos);
            if (okPos && oneBased >= 1 && oneBased <= columnCount()) {
                const int n = columnCount();
                int digitStyled = 0;
                bool digitPosLike = false;
                for (int i = 0; i < n; i++) {
                    const Column *c = d_table_private.column(i);
                    if (!c)
                        continue;
                    bool okC = false;
                    const qint64 idx = c->name().toLongLong(&okC);
                    if (okC && !c->name().isEmpty()) {
                        ++digitStyled;
                        if (idx >= 1 && idx <= 2 * qint64(n))
                            digitPosLike = true;
                    }
                }
                if (!(digitPosLike && 2 * digitStyled >= n))
                    return d_table_private.column(oneBased - 1);
            }
        }
        const int pos = name.indexOf(QLatin1Char('_'));
        if (pos >= 0) {
            const QString label = name.mid(pos + 1);
            for (int i = 0; i < columnCount(); i++) {
                Column *col = d_table_private.column(i);
                if (col && col->name() == label)
                    return col;
            }
        }
    }

    // A-32 unified lookup order (!legacy_kludge):
    // (1) exact short name (matched above)
    // (2) positional index (Excel letter A/B/... or 1-based number 1/2/...)
    // (3) exact long name, then unambiguous case-insensitive short/long name fallback
    if (!legacy_kludge && !name.isEmpty()) {
        auto isUpperAlphaName = [](const QString &s) {
            if (s.isEmpty())
                return false;
            for (const QChar ch : s)
                if (ch < QLatin1Char('A') || ch > QLatin1Char('Z'))
                    return false;
            return true;
        };
        auto isDigitName = [](const QString &s) {
            if (s.isEmpty())
                return false;
            for (const QChar ch : s)
                if (ch < QLatin1Char('0') || ch > QLatin1Char('9'))
                    return false;
            return true;
        };
        auto letterIndex = [](const QString &s) {
            qint64 idx = 0;
            for (const QChar ch : s) {
                idx = idx * 26 + (ch.unicode() - QLatin1Char('A').unicode() + 1);
                if (idx > 1000000)
                    break;
            }
            return idx;
        };
        // A table whose columns carry position-like names ("A", "B", ... or "1", "2", ..., the
        // default names) uses them as names. A reference in the same style that matches no column
        // then names a column that is gone (removed, or renamed without the formula following),
        // and reading the column now at that position would silently give the values of another
        // column. The positional reading is refused when the table names its columns in that
        // style: at least half of its columns carry a name in the style of the reference, and one
        // of them could itself be a position in this table or in the table before columns were
        // removed (1..2*columnCount). A lone physical-quantity name such as "C" in Time, Strain, C,
        // or names such as "X", "Y" or "2024" in a small table, do not count, so col("A") or
        // col("1") still reads by position there.
        auto tableHasPositionLikeName = [this](bool (*styleOf)(const QString &),
                                               qint64 (*indexOf)(const QString &)) {
            const int n = columnCount();
            int styled = 0;
            bool positionLike = false;
            for (int i = 0; i < n; i++) {
                const Column *col = d_table_private.column(i);
                if (col && styleOf(col->name())) {
                    ++styled;
                    const qint64 idx = indexOf(col->name());
                    if (idx >= 1 && idx <= 2 * qint64(n))
                        positionLike = true;
                }
            }
            return positionLike && 2 * styled >= n;
        };
        auto digitIndex = [](const QString &s) -> qint64 {
            bool ok = false;
            const qint64 v = s.toLongLong(&ok);
            return ok ? v : 0;
        };

        if (isUpperAlphaName(name) && !tableHasPositionLikeName(isUpperAlphaName, letterIndex)) {
            int alphaIdx = 0;
            for (const QChar ch : name) {
                alphaIdx = alphaIdx * 26 + (ch.unicode() - QLatin1Char('A').unicode() + 1);
                if (alphaIdx > columnCount())
                    break;
            }
            if (alphaIdx >= 1 && alphaIdx <= columnCount())
                return d_table_private.column(alphaIdx - 1);
        }

        bool okNum = false;
        const int oneBased = name.toInt(&okNum);
        if (okNum && oneBased >= 1 && oneBased <= columnCount()
            && !tableHasPositionLikeName(isDigitName, digitIndex))
            return d_table_private.column(oneBased - 1);

        for (int i = 0; i < columnCount(); i++) {
            Column *col = d_table_private.column(i);
            if (!col->longName().isEmpty() && col->longName() == name)
                return col;
        }

        // Unambiguous case-insensitive fallback for column short name, then long name (A-32).
        // If multiple columns share the case-insensitive name, refuse fallback cleanly.
        Column *ciShortMatch = nullptr;
        int ciShortCount = 0;
        for (int i = 0; i < columnCount(); i++) {
            Column *col = d_table_private.column(i);
            if (col->name().compare(name, Qt::CaseInsensitive) == 0) {
                ciShortMatch = col;
                ++ciShortCount;
            }
        }
        if (ciShortCount == 1)
            return ciShortMatch;
        if (ciShortCount > 1)
            return NULL;

        Column *ciLongMatch = nullptr;
        int ciLongCount = 0;
        for (int i = 0; i < columnCount(); i++) {
            Column *col = d_table_private.column(i);
            if (!col->longName().isEmpty()
                && col->longName().compare(name, Qt::CaseInsensitive) == 0) {
                ciLongMatch = col;
                ++ciLongCount;
            }
        }
        if (ciLongCount == 1)
            return ciLongMatch;
        if (ciLongCount > 1)
            return NULL;
    }

    return NULL;
}

void Table::setView(TableView *view)
{
    d_view = view;
    if (!d_view)
        return;
    addActionsToView();
    if (d_view)
        d_view->showComments(d_default_comment_visibility);
}

QWidget *Table::view()
{
#ifndef LEGACY_CODE_0_2_x
    if (!d_view)
        setView(new TableView(this));
#endif
    return d_view;
}

namespace {
//! Lets the view relayout once after a run of per-column inserts or removals.
struct BulkColumnChangeGuard
{
    QPointer<TableView> view;
    explicit BulkColumnChangeGuard(TableView *v) : view(v)
    {
        if (view)
            view->beginBulkColumnChange();
    }
    ~BulkColumnChangeGuard()
    {
        if (view)
            view->endBulkColumnChange();
    }
    BulkColumnChangeGuard(const BulkColumnChangeGuard &) = delete;
    BulkColumnChangeGuard &operator=(const BulkColumnChangeGuard &) = delete;
};

//! Undo and redo of a multi-column insert or removal replay one command per column. A marker
//! at each end of the macro brackets that replay so the view relayouts once (the macro runs
//! backwards on undo). The first redo, at the forward edit, is covered by
//! BulkColumnChangeGuard and does nothing here.
class BulkColumnChangeMarkerCmd : public QUndoCommand
{
public:
    BulkColumnChangeMarkerCmd(Table *table, bool opening,
                              std::shared_ptr<QPointer<TableView>> started)
        : d_table(table), d_opening(opening), d_started(std::move(started))
    {
    }
    void redo() override
    {
        if (d_first_redo) {
            d_first_redo = false;
            return;
        }
        d_opening ? begin() : end();
    }
    void undo() override { d_opening ? end() : begin(); }

private:
    void begin()
    {
        end(); // never leave an unmatched bracket behind
        if (d_table)
            *d_started = qobject_cast<TableView *>(d_table->view());
        if (*d_started)
            (*d_started)->beginBulkColumnChange();
    }
    void end()
    {
        if (*d_started)
            (*d_started)->endBulkColumnChange();
        d_started->clear();
    }

    QPointer<Table> d_table;
    bool d_opening;
    bool d_first_redo = true;
    std::shared_ptr<QPointer<TableView>> d_started;
};

class ColumnMixedTextsMapCmd : public QUndoCommand
{
public:
    ColumnMixedTextsMapCmd(Table *table, Column *col, const QVariantMap &oldMap,
                           const QVariantMap &newMap)
        : QUndoCommand(QObject::tr("Update mixed cell texts")),
          d_table(table),
          d_col(col),
          d_old(oldMap),
          d_new(newMap)
    {
    }
    void redo() override { apply(d_new); }
    void undo() override { apply(d_old); }

private:
    void apply(const QVariantMap &m)
    {
        if (!d_col)
            return;
        d_col->setProperty("_tg_mixed_texts", m.isEmpty() ? QVariant() : QVariant(m));
        if (d_table) {
            const int colIdx = d_table->columnIndex(d_col);
            const int rows = d_table->rowCount();
            if (colIdx >= 0 && rows > 0)
                emit d_table->dataChanged(0, colIdx, rows - 1, colIdx);
        }
    }

    QPointer<Table> d_table;
    QPointer<Column> d_col;
    QVariantMap d_old;
    QVariantMap d_new;
};

void pushMixedTextsMapChange(Table *tbl, Column *col, const QVariantMap &oldMap,
                             const QVariantMap &newMap)
{
    if (!col || oldMap == newMap)
        return;
    if (tbl && tbl->undoStack()) {
        tbl->exec(new ColumnMixedTextsMapCmd(tbl, col, oldMap, newMap));
    } else {
        col->setProperty("_tg_mixed_texts", newMap.isEmpty() ? QVariant() : QVariant(newMap));
        if (tbl) {
            const int colIdx = tbl->columnIndex(col);
            const int rows = tbl->rowCount();
            if (colIdx >= 0 && rows > 0)
                emit tbl->dataChanged(0, colIdx, rows - 1, colIdx);
        }
    }
}

class MixedShiftSuppressMarkerCmd : public QUndoCommand
{
public:
    MixedShiftSuppressMarkerCmd(Table *table, bool opening)
        : d_table(table), d_opening(opening)
    {
    }
    void redo() override
    {
        if (d_table)
            d_table->adjustMixedShiftSuppressDepth(d_opening ? 1 : -1);
    }
    void undo() override
    {
        if (d_table)
            d_table->adjustMixedShiftSuppressDepth(d_opening ? -1 : 1);
    }

private:
    QPointer<Table> d_table;
    bool d_opening;
};

//! Notes an insertion or removal of rows (Table::rowShifts()) at each end of its macro: the row
//! ranges have to be moved before the columns report their change, in both directions.
class RowShiftMarkerCmd : public QUndoCommand
{
public:
    RowShiftMarkerCmd(Table *table, bool opening, const RowShift &shift)
        : d_table(table), d_opening(opening), d_shift(shift)
    {
    }
    void redo() override { note(d_opening, false); }
    void undo() override { note(!d_opening, true); }

private:
    void note(bool now, bool undone)
    {
        if (!d_table || !now)
            return;
        d_shift.undone = undone;
        d_table->addRowShift(d_shift);
    }

    QPointer<Table> d_table;
    bool d_opening;
    RowShift d_shift;
};
} // namespace

RowRange::RowRange(const Table *table, int first, int last)
    : d_table(const_cast<Table *>(table)),
      d_first(first),
      d_last(last),
      d_seen(table ? table->rowShifts().size() : 0)
{
}

bool RowRange::isOf(const Table *table) const
{
    return table && d_table.data() == table;
}

bool RowRange::follow()
{
    const auto *table = static_cast<const Table *>(d_table.data());
    if (!table || isWhole())
        return false;
    const int oldFirst = d_first, oldLast = d_last;
    const QVector<RowShift> &shifts = table->rowShifts();
    for (; d_seen < shifts.size(); ++d_seen) {
        const RowShift &s = shifts.at(d_seen);
        if (!d_steps.isEmpty() && d_steps.last().id == s.id && d_steps.last().undone != s.undone) {
            // taken back: exactly the rows before the step, also those it had removed
            d_first = d_steps.last().first;
            d_last = d_steps.last().last;
            d_steps.removeLast();
            continue;
        }
        d_steps.append({ s.id, s.undone, d_first, d_last });
        const bool toEnd = d_last < 0;
        const int n = qAbs(s.count);
        if ((s.count > 0) != s.undone) { // rows inserted
            if (s.first <= d_first) {
                d_first += n;
                d_last += toEnd ? 0 : n;
            } else if (!toEnd && s.first <= d_last) {
                d_last += n;
            }
        } else {
            const int end = d_last + 1;
            d_first -= qBound(0, d_first - s.first, n);
            if (!toEnd) {
                d_last = end - qBound(0, end - s.first, n) - 1;
                if (d_last < d_first) { // empty; not [0, -1], the whole worksheet
                    d_first = qMax(1, d_first);
                    d_last = d_first - 1;
                }
            }
        }
    }
    return d_first != oldFirst || d_last != oldLast;
}

void Table::insertColumns(int before, QList<Column *> new_cols)
{
    if (new_cols.size() < 1 || before < 0 || before > columnCount())
        return;
    WAIT_CURSOR;
    BulkColumnChangeGuard bulk(d_view);
    beginMacro(QObject::tr("%1: insert %2 column(s)").arg(name()).arg(new_cols.size()));
    const int oldColCount = columnCount();
    // An appended column moves nothing, but a position-like name ("D", "4") can take over a
    // positional reference or make the table name its columns in that style (D1-03).
    bool positionLikeNewName = false;
    QHash<int, QString> insertedNames;
    for (int k = 0; k < new_cols.size(); ++k) {
        const QString nm = new_cols.at(k) ? new_cols.at(k)->name() : QString();
        insertedNames.insert(before + k, nm);
        bool allUpper = !nm.isEmpty();
        bool allDigit = !nm.isEmpty();
        for (const QChar ch : nm) {
            if (ch < QLatin1Char('A') || ch > QLatin1Char('Z'))
                allUpper = false;
            if (ch < QLatin1Char('0') || ch > QLatin1Char('9'))
                allDigit = false;
        }
        if (allUpper || allDigit)
            positionLikeNewName = true;
    }
    if (oldColCount > 0 && (before < oldColCount || positionLikeNewName)) {
        QHash<int, int> oldToNew;
        oldToNew.reserve(oldColCount);
        for (int i = 0; i < oldColCount; ++i)
            oldToNew.insert(i, i < before ? i : i + new_cols.size());
        rewriteFormulaColumnPositions(oldToNew, {}, oldColCount, insertedNames);
    }
    auto bulkView = std::make_shared<QPointer<TableView>>();
    exec(new BulkColumnChangeMarkerCmd(this, true, bulkView));
    int pos = before;
    foreach (Column *col, new_cols)
        insertChild(col, pos++);
    // remark: the TableInsertColumnsCmd will be created in completeAspectInsertion()
    exec(new BulkColumnChangeMarkerCmd(this, false, bulkView));
    endMacro();
    RESET_CURSOR;
}

void Table::removeColumns(int first, int count)
{
    if (count < 1 || first < 0
        || static_cast<qint64>(first) + static_cast<qint64>(count) > columnCount())
        return;
    WAIT_CURSOR;
    BulkColumnChangeGuard bulk(d_view);
    beginMacro(QObject::tr("%1: remove %2 column(s)").arg(name()).arg(count));
    {
        const int oldColCount = columnCount();
        QHash<int, int> oldToNew;
        QSet<int> removed;
        for (int i = 0; i < oldColCount; ++i) {
            if (i < first)
                oldToNew.insert(i, i);
            else if (i < first + count)
                removed.insert(i);
            else
                oldToNew.insert(i, i - count);
        }
        rewriteFormulaColumnPositions(oldToNew, removed, oldColCount);
    }
    // e.g. the curves that use these columns: removed and recorded here, before the columns go,
    // so Undo restores them after the columns are back
    emit columnsRemovalStarting(first, count);
    auto bulkView = std::make_shared<QPointer<TableView>>();
    exec(new BulkColumnChangeMarkerCmd(this, true, bulkView));
    QList<Column *> cols;
    for (int i = first; i < (first + count); i++)
        cols.append(d_table_private.column(i));
    // remark:  the TableRemoveColumnsCmd will be created in prepareAspectRemoval()
    foreach (Column *col, cols)
        removeChild(col);
    exec(new BulkColumnChangeMarkerCmd(this, false, bulkView));
    endMacro();
    RESET_CURSOR;
}

void Table::removeColumn(Column *col)
{
    removeColumns(columnIndex(col), 1);
}

void Table::removeRows(int first, int count)
{
    if (count < 1 || first < 0
        || static_cast<qint64>(first) + static_cast<qint64>(count) > rowCount())
        return;
    WAIT_CURSOR;
    const int new_row_count = d_table_private.rowCount() - count;
    beginMacro(QObject::tr("%1: remove %2 row(s)").arg(name()).arg(count));
    const RowShift shift{ d_row_shifts.size(), false, first, -count };
    exec(new RowShiftMarkerCmd(this, true, shift));
    exec(new MixedShiftSuppressMarkerCmd(this, true));
    // Defer formula auto-recalculation until all columns and the table row count have been
    // shrunk; otherwise removing rows from a later source column triggers dependent recalc
    // mid-loop while d_table_private.rowCount() still holds the old count, extending an
    // earlier formula column back to old_row_count.
    ++d_formula_recalc_defer_depth;
    int end = d_table_private.columnCount();
    QVector<QPair<Column *, QVariantMap>> oldMixed;
    oldMixed.reserve(end);
    for (int col = 0; col < end; col++) {
        Column *c = d_table_private.column(col);
        oldMixed.append(qMakePair(c, mixedCellTextsMap(c)));
        c->removeRows(first, count);
        shiftMixedCellTextsOnRowsRemoved(c, first, count);
    }
    for (const auto &entry : oldMixed) {
        const QVariantMap next = mixedCellTextsMap(entry.first);
        if (next != entry.second)
            pushMixedTextsMapChange(this, entry.first, entry.second, next);
    }
    exec(new TableSetNumberOfRowsCmd(d_table_private, new_row_count));
    exec(new MixedShiftSuppressMarkerCmd(this, false));
    --d_formula_recalc_defer_depth;
    if (d_formula_recalc_defer_depth == 0 && end > 0) {
        if (new_row_count > 0) {
            const QVariant prevIncludeChanged = property("_tg_recalc_include_changed");
            setProperty("_tg_recalc_include_changed", true);
            runAsCommand([&]() { emit dataChanged(0, 0, new_row_count - 1, end - 1); });
            setProperty("_tg_recalc_include_changed", prevIncludeChanged);
        } else if (::Table *legacy = qobject_cast<::Table *>(d_view.data())) {
            legacy->scheduleOrRunDependentRecalc(-1, 0);
        }
    }
    exec(new RowShiftMarkerCmd(this, false, shift));
    endMacro();
    RESET_CURSOR;
}

void Table::insertRows(int before, int count)
{
    if (count < 1 || before < 0 || before > rowCount())
        return;
    const int old_row_count = rowCount();
    const qint64 new_row_count64 =
            static_cast<qint64>(old_row_count) + static_cast<qint64>(count);
    if (new_row_count64 > (std::numeric_limits<int>::max)())
        return;
    WAIT_CURSOR;
    const int new_row_count = static_cast<int>(new_row_count64);
    beginMacro(QObject::tr("%1: insert %2 row(s)").arg(name()).arg(count));
    const bool appended = before == old_row_count; // moves no row
    const RowShift shift{ d_row_shifts.size(), false, before, count };
    if (!appended)
        exec(new RowShiftMarkerCmd(this, true, shift));
    exec(new MixedShiftSuppressMarkerCmd(this, true));
    // Defer formula auto-recalculation until all columns have inserted the new rows and had
    // full-column formulas extended; otherwise col 0's rowsAboutToBeInserted -> setRowCount()
    // triggers dependent recalc mid-loop while later formula columns still have their old rows.
    ++d_formula_recalc_defer_depth;
    int end = d_table_private.columnCount();
    QVector<QPair<Column *, QVariantMap>> oldMixed;
    oldMixed.reserve(end);
    for (int col = 0; col < end; col++) {
        Column *c = d_table_private.column(col);
        oldMixed.append(qMakePair(c, mixedCellTextsMap(c)));
        c->insertRows(before, count);
        if (before > 0 && before == old_row_count) {
            const QList<Interval<int>> fivs = c->formulaIntervals();
            if (fivs.size() == 1 && fivs.first().start() == 0
                && fivs.first().end() == old_row_count - 1) {
                c->setFormula(Interval<int>(0, new_row_count - 1),
                              c->formula(fivs.first().start()));
            }
        }
        shiftMixedCellTextsOnRowsInserted(c, before, count);
    }
    for (const auto &entry : oldMixed) {
        const QVariantMap next = mixedCellTextsMap(entry.first);
        if (next != entry.second)
            pushMixedTextsMapChange(this, entry.first, entry.second, next);
    }
    setRowCount(new_row_count);
    exec(new MixedShiftSuppressMarkerCmd(this, false));
    --d_formula_recalc_defer_depth;
    if (d_formula_recalc_defer_depth == 0 && end > 0 && new_row_count > before) {
        const QVariant prevIncludeChanged = property("_tg_recalc_include_changed");
        setProperty("_tg_recalc_include_changed", true);
        runAsCommand([&]() { emit dataChanged(before, 0, new_row_count - 1, end - 1); });
        setProperty("_tg_recalc_include_changed", prevIncludeChanged);
    }
    if (!appended)
        exec(new RowShiftMarkerCmd(this, false, shift));
    endMacro();
    RESET_CURSOR;
}

void Table::setRowCount(int new_size)
{
    if ((new_size < 0) || (new_size == d_table_private.rowCount()))
        return;
    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: set the number of rows to %2").arg(name()).arg(new_size));
    if (new_size < d_table_private.rowCount()) {
        exec(new MixedShiftSuppressMarkerCmd(this, true));
        // Defer formula auto-recalculation until all columns and the table row count have been
        // shrunk; otherwise shrinking a later source column triggers dependent recalc mid-loop
        // while d_table_private.rowCount() still holds the old count.
        ++d_formula_recalc_defer_depth;
        int end = d_table_private.columnCount();
        QVector<QPair<Column *, QVariantMap>> oldMixed;
        oldMixed.reserve(end);
        for (int col = 0; col < end; col++) {
            Column *col_ptr = d_table_private.column(col);
            if (col_ptr->rowCount() > new_size) {
                oldMixed.append(qMakePair(col_ptr, mixedCellTextsMap(col_ptr)));
                const int removeCount = col_ptr->rowCount() - new_size;
                col_ptr->removeRows(new_size, removeCount);
                shiftMixedCellTextsOnRowsRemoved(col_ptr, new_size, removeCount);
            }
        }
        for (const auto &entry : oldMixed) {
            const QVariantMap next = mixedCellTextsMap(entry.first);
            if (next != entry.second)
                pushMixedTextsMapChange(this, entry.first, entry.second, next);
        }
        exec(new TableSetNumberOfRowsCmd(d_table_private, new_size));
        exec(new MixedShiftSuppressMarkerCmd(this, false));
        --d_formula_recalc_defer_depth;
        if (d_formula_recalc_defer_depth == 0 && end > 0) {
            if (new_size > 0) {
                const QVariant prevIncludeChanged = property("_tg_recalc_include_changed");
                setProperty("_tg_recalc_include_changed", true);
                runAsCommand([&]() { emit dataChanged(0, 0, new_size - 1, end - 1); });
                setProperty("_tg_recalc_include_changed", prevIncludeChanged);
            } else if (::Table *legacy = qobject_cast<::Table *>(d_view.data())) {
                legacy->scheduleOrRunDependentRecalc(-1, 0);
            }
        }
    } else {
        exec(new TableSetNumberOfRowsCmd(d_table_private, new_size));
    }
    endMacro();
    RESET_CURSOR;
}

int Table::columnCount() const
{
    return d_table_private.columnCount();
}

int Table::rowCount() const
{
    return d_table_private.rowCount();
}

int Table::columnCount(SciDAVis::PlotDesignation pd) const
{
    int count = 0;
    int cols = columnCount();
    for (int i = 0; i < cols; i++)
        if (column(i)->plotDesignation() == pd)
            count++;

    return count;
}

QStringList Table::nextSequentialColumnNames(int count) const
{
    QStringList out;
    if (count <= 0)
        return out;
    QSet<QString> existing;
    int maxNum = columnCount();
    int digitCount = 0;
    int alphaCount = 0;
    int maxAlphaIdx = columnCount() - 1;
    auto parseAlphaIdx = [](const QString &nm) -> int {
        if (nm.isEmpty())
            return -1;
        int acc = 0;
        for (const QChar ch : nm) {
            if (ch < QLatin1Char('A') || ch > QLatin1Char('Z'))
                return -1;
            acc = acc * 26 + (ch.unicode() - 'A' + 1);
        }
        return acc - 1;
    };
    for (int i = 0; i < columnCount(); ++i) {
        const Column *c = column(i);
        if (!c)
            continue;
        const QString nm = c->name();
        existing.insert(nm);
        bool ok = false;
        const int v = nm.toInt(&ok);
        if (ok) {
            ++digitCount;
            if (v > maxNum)
                maxNum = v;
        }
        const int aIdx = parseAlphaIdx(nm);
        if (aIdx >= 0) {
            ++alphaCount;
            if (aIdx > maxAlphaIdx)
                maxAlphaIdx = aIdx;
        }
    }
    Q_UNUSED(alphaCount);
    const bool useAlpha = (columnCount() == 0) || (digitCount != columnCount());
    out.reserve(count);
    if (useAlpha) {
        int cand = qMax(0, maxAlphaIdx + 1);
        for (int k = 0; k < count; ++k) {
            while (existing.contains(originColumnLetter(cand)))
                ++cand;
            const QString name = originColumnLetter(cand);
            existing.insert(name);
            out << name;
            ++cand;
        }
        return out;
    }
    int candidate = maxNum + 1;
    for (int k = 0; k < count; ++k) {
        while (existing.contains(QString::number(candidate)))
            ++candidate;
        const QString name = QString::number(candidate);
        existing.insert(name);
        out << name;
        ++candidate;
    }
    return out;
}

void Table::setColumnCount(int new_size)
{
    int old_size = columnCount();
    if (old_size == new_size || new_size < 0)
        return;

    WAIT_CURSOR;
    if (new_size < old_size)
        removeColumns(new_size, old_size - new_size);
    else {
        QList<Column *> cols;
        const QStringList names = nextSequentialColumnNames(new_size - old_size);
        for (const QString &nm : names) {
            Column *new_col = new Column(nm, SciDAVis::ColumnMode::Numeric);
            new_col->setPlotDesignation(SciDAVis::Y);
            cols << new_col;
        }
        appendColumns(cols);
    }
    RESET_CURSOR;
}

int Table::columnIndex(const Column *col) const
{
    return d_table_private.columnIndex(col);
}

void Table::clear()
{
    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: clear").arg(name()));
    int cols = columnCount();
    for (int i = 0; i < cols; i++)
        column(i)->clear();
    endMacro();
    RESET_CURSOR;
}

void Table::clearMasks()
{
    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: clear all masks").arg(name()));
    int cols = columnCount();
    for (int i = 0; i < cols; i++)
        column(i)->clearMasks();
    endMacro();
    RESET_CURSOR;
}

bool Table::fitsProjectFile(qint64 rows, qint64 columns)
{
    constexpr qint64 kMaxLoadRows = 25000000;
    constexpr qint64 kMaxLoadColumns = 65536;
    constexpr qint64 kMaxLoadCells = 25000000;
    return rows <= kMaxLoadRows && columns <= kMaxLoadColumns && rows * columns <= kMaxLoadCells;
}

bool Table::canGrowTo(qint64 rows, qint64 columns)
{
    if ((rows <= rowCount() && columns <= columnCount()) || fitsProjectFile(rows, columns))
        return true;
    if (ApplicationWindow *app =
                d_view ? qobject_cast<ApplicationWindow *>(d_view->window()) : nullptr)
        app->showUxHint(app->tr("Worksheet %1 cannot have %2 rows and %3 columns: a project file "
                                "holds at most 25,000,000 cells per worksheet.")
                                .arg(name(), QString::number(rows), QString::number(columns)));
    return false;
}

void Table::addColumn()
{
    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: add column").arg(name()));
    setColumnCount(columnCount() + 1);
    endMacro();
    RESET_CURSOR;
}

bool Table::hasColumnSelection()
{
    if (!d_view)
        return false;
    if (d_view->selectedColumnCount() >= 1)
        return true;
    if (ApplicationWindow *app = qobject_cast<ApplicationWindow *>(d_view->window()))
        app->showUxHint(app->tr("Select a column in worksheet %1 first.").arg(name()));
    return false;
}

void Table::addColumns()
{
    if (!hasColumnSelection())
        return;
    WAIT_CURSOR;
    int count = d_view->selectedColumnCount(false);
    if (!canGrowTo(rowCount(), qint64(columnCount()) + count)) {
        RESET_CURSOR;
        return;
    }
    beginMacro(QObject::tr("%1: add %2 column(s)").arg(name()).arg(count));
    setColumnCount(columnCount() + count);
    endMacro();
    RESET_CURSOR;
}

//! Puts copied cells on the clipboard: tab-separated text and, for ToriGraph, the cells.
static void setClipboardCellsWithRetry(const CopiedCells &cells)
{
    QClipboard *cb = QApplication::clipboard();
    if (!cb)
        return;
    QStringList lines;
    for (const QVector<CopiedCells::Cell> &row : cells.rows) {
        QStringList line;
        for (const CopiedCells::Cell &cell : row)
            line << quoteTsvCell(cell.text);
        lines << line.join(QLatin1Char('\t'));
    }
    const QString text = lines.join(QLatin1Char('\n'));
    const QByteArray bytes = cells.toBytes();
    for (int attempt = 0; attempt < 20; ++attempt) {
        auto *mime = new QMimeData;
        mime->setText(text);
        mime->setData(CopiedCells::mimeType(), bytes);
        cb->setMimeData(mime);
        if (cb->text() == text && cb->mimeData()
            && cb->mimeData()->hasFormat(CopiedCells::mimeType()))
            return;
        // On Windows, another process (e.g. Clipboard History) may hold OpenClipboard
        // while waiting for our STA thread to answer a previous OLE clipboard GetData call;
        // pump non-user-input events so it can release the clipboard before we retry.
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
        QThread::msleep(20);
    }
}

static CopiedCells::Cell copiedCell(Table *table, int row, int col, bool formulaMode)
{
    CopiedCells::Cell cell;
    Column *col_ptr = table->column(col);
    if (!col_ptr)
        return cell;
    if (formulaMode) {
        cell.text = col_ptr->formula(row);
    } else if (col_ptr->dataType() == SciDAVis::TypeDouble) {
        if (col_ptr->isInvalid(row) || col_ptr->rowCount() <= row) {
            // Copy invalid / missing cells as empty string (""), not "-"
            cell.text = Table::mixedCellText(col_ptr, row);
        } else {
            Double2StringFilter *out_fltr =
                    static_cast<Double2StringFilter *>(col_ptr->outputFilter());
            // create a copy of current locale
            QLocale noSeparators;
            // we do not need separators on output!
            noSeparators.setNumberOptions(noSeparators.numberOptions()
                                          | QLocale::OmitGroupSeparator);
            cell.kind = CopiedCells::Number;
            cell.value = col_ptr->valueAt(row);
            cell.text = CopiedCells::numberText(noSeparators, cell.value,
                                                copyNumberFormat(out_fltr->numericFormat()));
        }
    } else {
        if (col_ptr->columnMode() == SciDAVis::ColumnMode::Text)
            cell.kind = CopiedCells::Text;
        if (!col_ptr->isInvalid(row) && col_ptr->rowCount() > row)
            cell.text = table->text(row, col);
    }
    return cell;
}

void Table::cutSelection()
{
    if (!d_view)
        return;
    int first = d_view->firstSelectedRow();
    if (first < 0)
        return;

    WAIT_CURSOR;
    copySelection();
    if (!d_view) {
        RESET_CURSOR;
        return;
    }
    beginMacro(tr("%1: cut selected cell(s)").arg(name()));
    clearSelectedCells();
    endMacro();
    RESET_CURSOR;
}

void Table::copySelection()
{
    if (!d_view)
        return;
    int first_col = d_view->firstSelectedColumn(false);
    if (first_col == -1)
        return;
    int last_col = d_view->lastSelectedColumn(false);
    if (last_col == -2)
        return;
    int first_row = d_view->firstSelectedRow(false);
    if (first_row == -1)
        return;
    int last_row = d_view->lastSelectedRow(false);
    if (last_row == -2)
        return;
    int cols = last_col - first_col + 1;
    int rows = last_row - first_row + 1;

    WAIT_CURSOR;
    const bool formulaMode = d_view->formulaModeActive();
    CopiedCells copied;
    for (int r = 0; r < rows; r++) {
        QVector<CopiedCells::Cell> cells(cols);
        for (int c = 0; c < cols; c++) {
            if (d_view->isCellSelected(first_row + r, first_col + c))
                cells[c] = copiedCell(this, first_row + r, first_col + c, formulaMode);
        }
        copied.rows.append(cells);
    }
    setClipboardCellsWithRetry(copied);
    RESET_CURSOR;
}

void Table::copySelectionWithHeaders()
{
    if (!d_view)
        return;
    int first_col = d_view->firstSelectedColumn(false);
    int last_col = d_view->lastSelectedColumn(false);
    int first_row = d_view->firstSelectedRow(false);
    int last_row = d_view->lastSelectedRow(false);
    const bool copyAll = (d_view->firstSelectedColumn(false) < 0 || d_view->firstSelectedRow(false) < 0);
    if (copyAll || last_col < first_col) {
        if (columnCount() <= 0)
            return;
        first_col = 0;
        last_col = columnCount() - 1;
        first_row = 0;
        last_row = rowCount() - 1;
    }

    WAIT_CURSOR;
    CopiedCells copied;
    QVector<CopiedCells::Cell> nameRow;
    QVector<CopiedCells::Cell> unitRow;
    bool anyUnit = false;
    for (int c = first_col; c <= last_col; ++c) {
        Column *col_ptr = column(c);
        const QString ln = col_ptr ? col_ptr->longName().trimmed() : QString();
        const QString hdr = !ln.isEmpty() ? ln : (col_ptr ? col_ptr->name() : QString());
        nameRow.append({ CopiedCells::Text, 0.0, hdr });
        const QString u = col_ptr ? col_ptr->units().trimmed() : QString();
        if (!u.isEmpty())
            anyUnit = true;
        unitRow.append({ CopiedCells::Text, 0.0, u });
    }
    copied.rows.append(nameRow);
    if (anyUnit)
        copied.rows.append(unitRow);
    copied.headerRows = copied.rows.size();

    const bool formulaMode = d_view->formulaModeActive();
    for (int r = first_row; r <= last_row; ++r) {
        QVector<CopiedCells::Cell> rowCells(last_col - first_col + 1);
        for (int c = first_col; c <= last_col; ++c) {
            if (copyAll || d_view->isCellSelected(r, c))
                rowCells[c - first_col] = copiedCell(this, r, c, formulaMode);
        }
        copied.rows.append(rowCells);
    }
    setClipboardCellsWithRetry(copied);
    RESET_CURSOR;
}

void Table::fillSelectionDown()
{
    if (::Table *legacy = qobject_cast<::Table *>(d_view.data()))
        legacy->fillSelectionDown();
}

void Table::showFindReplaceDialog()
{
    if (::Table *legacy = qobject_cast<::Table *>(d_view.data()))
        legacy->showFindReplaceDialog(true);
}

void Table::reimportFromSource()
{
    if (::Table *legacy = qobject_cast<::Table *>(d_view.data()))
        legacy->reimportFromSource();
}

void Table::pasteIntoSelection(const bool isTransposed)
{
    if (!d_view)
        return;
    // Menu / context-menu paste and Ctrl+V share one implementation (::Table::pasteText):
    // tab first, leading empty cells kept, header/unit rows promoted, column-wise bulk writes
    // under one Undo step.
    if (::Table *legacy = qobject_cast<::Table *>(d_view.data())) {
        legacy->pasteSelection(isTransposed);
        return;
    }
    if (columnCount() < 1 || rowCount() < 1)
        return;

    WAIT_CURSOR;
    beginMacro(tr("%1: paste from clipboard").arg(name()));

    int first_col = d_view->firstSelectedColumn(false);
    int last_col = d_view->lastSelectedColumn(false);
    int first_row = d_view->firstSelectedRow(false);
    int last_row = d_view->lastSelectedRow(false);
    int input_row_count = 0;
    int input_col_count = 0;
    int rows, cols;

    const QClipboard *clipboard = QApplication::clipboard();
    const QMimeData *mimeData = clipboard->mimeData();

    if (mimeData->hasText()) {
        QString input_str = clipboard->text().trimmed();
        QList<QStringList> cell_texts;
        QStringList input_rows(input_str.split(QRegExp("\\n|\\r\\n|\\r")));
        for (int i = 0; i < input_rows.count(); i++) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
            auto cells = input_rows.at(i).trimmed().split(QRegExp("( +|\\s)"), Qt::KeepEmptyParts);
#else
            auto cells = input_rows.at(i).trimmed().split(QRegExp("( +|\\s)"), QString::KeepEmptyParts);
#endif
            if (isTransposed) {
                for (; cells.count() > cell_texts.count();)
                    cell_texts.append(QStringList());
                auto jj = 0;
                for (const auto &cell : cells)
                    cell_texts[jj++].append(cell);
            } else
                cell_texts.append(cells);
        }
        input_row_count = cell_texts.count();
        input_col_count = std::max_element(cell_texts.cbegin(), cell_texts.cend(),
                                           [](const QStringList &a, const QStringList &b) {
                                               return a.count() > b.count();
                                           })
                                  ->count();
        if ((first_col == -1 || first_row == -1)
            || (last_row == first_row && last_col == first_col))
        // if the is no selection or only one cell selected, the
        // selection will be expanded to the needed size from the current cell
        {
            int current_row, current_col;
            d_view->getCurrentCell(&current_row, &current_col);
            if (current_row == -1)
                current_row = 0;
            if (current_col == -1)
                current_col = 0;
            d_view->setCellSelected(current_row, current_col);
            first_col = current_col;
            first_row = current_row;
            last_row = first_row + input_row_count - 1;
            last_col = first_col + input_col_count - 1;
            // resize the table if necessary
            if (last_col >= columnCount()) {
                QList<Column *> cols;
                const QStringList names = nextSequentialColumnNames(last_col + 1 - columnCount());
                for (const QString &nm : names) {
                    Column *new_col = new Column(nm, SciDAVis::ColumnMode::Numeric);
                    new_col->setPlotDesignation(SciDAVis::Y);
                    cols << new_col;
                }
                appendColumns(cols);
            }
            if (last_row >= rowCount())
                appendRows(last_row + 1 - rowCount());
            // select the rectangle to be pasted in
            d_view->setCellsSelected(first_row, first_col, last_row, last_col);
        }

        rows = last_row - first_row + 1;
        cols = last_col - first_col + 1;
        if ((d_view->formulaModeActive()) || (d_view->hasMultiSelection())) {
            for (int r = 0; r < rows && r < input_row_count; r++) {
                for (int c = 0; c < cols && c < input_col_count; c++) {
                    if (d_view->isCellSelected(first_row + r, first_col + c)
                        && (c < cell_texts.at(r).count())) {
                        Column *col_ptr = d_table_private.column(first_col + c);
                        col_ptr->setFormula(first_row + r, cell_texts.at(r).at(c));
                        col_ptr->setInvalid(first_row + r, false);
                    }
                }
            }
        } else {
            QList<QStringList> cols_texts;
            // transpose clipboard data to use replaceTexts
            for (int c = 0; c < input_col_count; c++) {
                QStringList cur_column;
                for (int r = 0; r < input_row_count; r++) {
                    if (c < cell_texts.at(r).size()) {
                        cur_column << cell_texts.at(r).at(c);
                    } else {
                        cur_column << QString();
                    }
                }
                cols_texts << cur_column;
            }

            auto &settings = ApplicationWindow::getSettings();
            bool convertToTextColumn =
                    settings.value("/General/SetColumnTypeToTextOnInvalidInput", true).toBool();

            for (int c = 0; c < cols && c < input_col_count; c++) {
                Column *col_ptr = d_table_private.column(first_col + c);
                if (convertToTextColumn && (col_ptr->columnMode() == SciDAVis::ColumnMode::Numeric)) {
                    auto filter = dynamic_cast<String2DoubleFilter *>(col_ptr->inputFilter());
                    if (nullptr != filter)
                        for (const auto &value : cols_texts.at(c))
                            if (("-" != value) && (filter->isInvalid(value))) {
                                convertColumnToTextKeepingMixed(col_ptr);
                                break;
                            }
                }
                col_ptr->asStringColumn()->replaceTexts(first_row, cols_texts.at(c).mid(0, rows));
            }
        }

        recalculateSelectedCells();
    }
    endMacro();
    RESET_CURSOR;
}

void Table::pasteIntoSelectionTransposed()
{
    return pasteIntoSelection(true);
}

void Table::maskSelection()
{
    if (!d_view)
        return;
    int first = d_view->firstSelectedRow();
    int last = d_view->lastSelectedRow();
    if (first < 0)
        return;

    WAIT_CURSOR;
    beginMacro(tr("%1: mask selected cell(s)").arg(name()));
    QList<Column *> list = d_view->selectedColumns();
    foreach (Column *col_ptr, list) {
        int col = columnIndex(col_ptr);
        // the runs of selected rows with one command per column: one setMasked(Interval) per
        // run copied all the masks of the column for each command (grew with the square of
        // the runs for a scattered selection)
        QList<Interval<int>> runs;
        for (int row = first; row <= last; row++) {
            if (!d_view->isCellSelected(row, col))
                continue;
            int runEnd = row;
            while (runEnd < last && d_view->isCellSelected(runEnd + 1, col))
                ++runEnd;
            runs.append(Interval<int>(row, runEnd));
            row = runEnd;
        }
        col_ptr->setMaskedIntervals(runs, true);
    }
    endMacro();
    RESET_CURSOR;
}

void Table::unmaskSelection()
{
    if (!d_view)
        return;
    int first = d_view->firstSelectedRow();
    int last = d_view->lastSelectedRow();
    if (first < 0)
        return;

    WAIT_CURSOR;
    beginMacro(tr("%1: unmask selected cell(s)").arg(name()));
    QList<Column *> list = d_view->selectedColumns();
    foreach (Column *col_ptr, list) {
        int col = columnIndex(col_ptr);
        // the runs of selected rows with one command per column: one setMasked(Interval) per
        // run copied all the masks of the column for each command (grew with the square of
        // the runs for a scattered selection)
        QList<Interval<int>> runs;
        for (int row = first; row <= last; row++) {
            if (!d_view->isCellSelected(row, col))
                continue;
            int runEnd = row;
            while (runEnd < last && d_view->isCellSelected(runEnd + 1, col))
                ++runEnd;
            runs.append(Interval<int>(row, runEnd));
            row = runEnd;
        }
        col_ptr->setMaskedIntervals(runs, false);
    }
    endMacro();
    RESET_CURSOR;
}

void Table::setFormulaForSelection()
{
    if (!d_view)
        return;
    d_view->showControlFormulaTab();
}

void Table::recalculateSelectedCells()
{
    if (!d_view)
        return;
#ifdef LEGACY_CODE_0_2_x
    WAIT_CURSOR;
    beginMacro(tr("%1: apply formula to selection").arg(name()));
    emit recalculate();
    endMacro();
    RESET_CURSOR;
#endif
}

namespace {
// Values written into cells replace the formulas of these cells, as typing a value does
// (TableModel::setData); otherwise the next recalculation of the column brings the old
// formula results back. Call it before the values are written: a column that reads its own rows
// (a running sum) is recalculated with each write.
void clearFormulasInRows(Column *col, int first, int last)
{
    if (!col->formulaIntervals().isEmpty())
        col->setFormula(Interval<int>(first, last), QString());
}
} // namespace

void Table::fillSelectedCellsWithRowNumbers()
{
    if (!hasColumnSelection())
        return;
    int first = d_view->firstSelectedRow();
    int last = d_view->lastSelectedRow();
    if (first < 0)
        return;

    WAIT_CURSOR;
    beginMacro(tr("%1: fill cells with row numbers").arg(name()));
    foreach (Column *col_ptr, d_view->selectedColumns()) {
        int col = columnIndex(col_ptr);
        int runStart = -1;
        switch (col_ptr->columnMode()) {
        case SciDAVis::ColumnMode::Numeric: {
            QVector<qreal> run;
            auto flushRun = [&]() {
                if (runStart >= 0 && !run.isEmpty()) {
                    clearFormulasInRows(col_ptr, runStart, runStart + run.size() - 1);
                    col_ptr->replaceValues(runStart, run);
                    // the rows written hold a value now: a text left there before goes (R2A-02)
                    dropMixedCellTextsInRows(col_ptr, runStart, runStart + run.size() - 1);
                }
                runStart = -1;
                run.clear();
            };
            for (int row = first; row <= last; row++) {
                if (d_view->isCellSelected(row, col)) {
                    if (runStart < 0)
                        runStart = row;
                    run.append(row + 1);
                } else {
                    flushRun();
                }
            }
            flushRun();
            break;
        }
        case SciDAVis::ColumnMode::Text: {
            QStringList run;
            auto flushRun = [&]() {
                if (runStart >= 0 && !run.isEmpty()) {
                    clearFormulasInRows(col_ptr, runStart, runStart + run.size() - 1);
                    col_ptr->replaceTexts(runStart, run);
                }
                runStart = -1;
                run.clear();
            };
            for (int row = first; row <= last; row++) {
                if (d_view->isCellSelected(row, col)) {
                    if (runStart < 0)
                        runStart = row;
                    run << QString::number(row + 1);
                } else {
                    flushRun();
                }
            }
            flushRun();
            break;
        }
        default:
            break;
        }
    }
    endMacro();
    RESET_CURSOR;
}

void Table::fillSelectedCellsWithRandomNumbers()
{
    if (!hasColumnSelection())
        return;
    int first = d_view->firstSelectedRow();
    int last = d_view->lastSelectedRow();
    if (first < 0)
        return;

    WAIT_CURSOR;
    beginMacro(tr("%1: fill cells with random values").arg(name()));
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
    QRandomGenerator(QTime::currentTime().msec());
#else
    qsrand(QTime::currentTime().msec());
#endif
    foreach (Column *col_ptr, d_view->selectedColumns()) {
        int col = columnIndex(col_ptr);
        int runStart = -1;
        switch (col_ptr->columnMode()) {
        case SciDAVis::ColumnMode::Numeric: {
            QVector<qreal> run;
            auto flushRun = [&]() {
                if (runStart >= 0 && !run.isEmpty()) {
                    clearFormulasInRows(col_ptr, runStart, runStart + run.size() - 1);
                    col_ptr->replaceValues(runStart, run);
                    // the rows written hold a value now: a text left there before goes (R2A-02)
                    dropMixedCellTextsInRows(col_ptr, runStart, runStart + run.size() - 1);
                }
                runStart = -1;
                run.clear();
            };
            for (int row = first; row <= last; row++) {
                if (d_view->isCellSelected(row, col)) {
                    if (runStart < 0)
                        runStart = row;
                    run.append(
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
                            QRandomGenerator::global()->generateDouble()
#else
                            double(qrand()) / double(RAND_MAX)
#endif
                    );
                } else {
                    flushRun();
                }
            }
            flushRun();
            break;
        }
        case SciDAVis::ColumnMode::Text: {
            QStringList run;
            auto flushRun = [&]() {
                if (runStart >= 0 && !run.isEmpty()) {
                    clearFormulasInRows(col_ptr, runStart, runStart + run.size() - 1);
                    col_ptr->replaceTexts(runStart, run);
                }
                runStart = -1;
                run.clear();
            };
            for (int row = first; row <= last; row++) {
                if (d_view->isCellSelected(row, col)) {
                    if (runStart < 0)
                        runStart = row;
                    run << QString::number(
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
                            QRandomGenerator::global()->generateDouble());
#else
                            double(qrand()) / double(RAND_MAX));
#endif
                } else {
                    flushRun();
                }
            }
            flushRun();
            break;
        }
        case SciDAVis::ColumnMode::DateTime:
        case SciDAVis::ColumnMode::Month:
        case SciDAVis::ColumnMode::Day: {
            QList<QDateTime> run;
            auto flushRun = [&]() {
                if (runStart >= 0 && !run.isEmpty()) {
                    clearFormulasInRows(col_ptr, runStart, runStart + run.size() - 1);
                    col_ptr->replaceDateTimes(runStart, run);
                }
                runStart = -1;
                run.clear();
            };
            QDate earliestDate(1, 1, 1);
            QDate latestDate(2999, 12, 31);
            QTime midnight(0, 0, 0, 0);
            for (int row = first; row <= last; row++) {
                if (d_view->isCellSelected(row, col)) {
                    if (runStart < 0)
                        runStart = row;
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
                    run << QDateTime(
                            earliestDate.addDays(QRandomGenerator::global()->generateDouble()
                                                 * ((double)earliestDate.daysTo(latestDate))),
                            midnight.addMSecs(static_cast<int>(
                                    QRandomGenerator::global()->bounded(24 * 60 * 60 * 1000))));
#else
                    run << QDateTime(
                            earliestDate.addDays(((double)qrand())
                                                 * ((double)earliestDate.daysTo(latestDate))
                                                 / ((double)RAND_MAX)),
                            midnight.addMSecs(((qint64)qrand()) * 1000 * 60 * 60 * 24 / RAND_MAX));
#endif
                } else {
                    flushRun();
                }
            }
            flushRun();
            break;
        }
        }
    }
    endMacro();
    RESET_CURSOR;
}

void Table::sortTable()
{
    QList<Column *> cols;

    for (int i = 0; i < columnCount(); i++)
        cols.append(column(i));

    sortDialog(cols);
}

void Table::insertEmptyColumns()
{
    if (!hasColumnSelection())
        return;
    int first = d_view->firstSelectedColumn();
    int last = d_view->lastSelectedColumn();
    if (first < 0)
        return;
    int count, current = first;
    QList<Column *> cols;

    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: insert empty column(s)").arg(name()));
    while (current <= last) {
        current = first + 1;
        while (current <= last && d_view->isColumnSelected(current))
            current++;
        count = current - first;
        const QStringList names = nextSequentialColumnNames(count);
        for (const QString &nm : names) {
            Column *new_col = new Column(nm, SciDAVis::ColumnMode::Numeric);
            new_col->setPlotDesignation(SciDAVis::Y);
            cols << new_col;
        }
        insertColumns(first, cols);
        cols.clear();
        current += count;
        last += count;
        while (current <= last && !d_view->isColumnSelected(current))
            current++;
        first = current;
    }
    endMacro();
    RESET_CURSOR;
}

void Table::removeSelectedColumns()
{
    if (!hasColumnSelection())
        return;
    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: remove selected column(s)").arg(name()));

    QList<Column *> list = d_view->selectedColumns();
    foreach (Column *ptr, list)
        removeColumn(ptr);

    endMacro();
    RESET_CURSOR;
}

void Table::clearSelectedColumns()
{
    if (!hasColumnSelection())
        return;
    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: clear selected column(s)").arg(name()));

    QList<Column *> list = d_view->selectedColumns();
    const bool formulaMode = d_view->formulaModeActive();
    foreach (Column *ptr, list) {
        if (!ptr->formulaIntervals().isEmpty())
            ptr->clearFormulas(); // they would fill the cleared column again
        if (!formulaMode)
            ptr->clear();
    }

    endMacro();
    RESET_CURSOR;
}

void Table::setSelectionAs(SciDAVis::PlotDesignation pd)
{
    if (!hasColumnSelection())
        return;
    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: set plot designation(s)").arg(name()));

    QList<Column *> list = d_view->selectedColumns();
    foreach (Column *ptr, list) {
        if (ptr->property("_tg_label_role").toBool())
            ptr->setLabelRole(false);
        ptr->setPlotDesignation(pd);
    }

    endMacro();
    RESET_CURSOR;
}

void Table::setSelectedColumnsAsX()
{
    setSelectionAs(SciDAVis::X);
}

void Table::setSelectedColumnsAsY()
{
    setSelectionAs(SciDAVis::Y);
}

void Table::setSelectedColumnsAsZ()
{
    setSelectionAs(SciDAVis::Z);
}

void Table::setSelectedColumnsAsYError()
{
    setSelectionAs(SciDAVis::yErr);
}

void Table::setSelectedColumnsAsXError()
{
    setSelectionAs(SciDAVis::xErr);
}

void Table::setSelectedColumnsAsNone()
{
    setSelectionAs(SciDAVis::noDesignation);
}

namespace {
// Writes values[row] back only for the rows flagged in `write`, one replaceValues() per
// contiguous run, so the other rows keep both their value and their invalid flag (a single
// replaceValues(0, ...) over the whole column used to turn empty cells into valid zeros).
void normalizeReplaceRowRuns(Column *col, const QVector<qreal> &values, const QVector<bool> &write)
{
    const int n = values.size();
    int row = 0;
    while (row < n) {
        if (!write.at(row)) {
            ++row;
            continue;
        }
        int last = row;
        while (last + 1 < n && write.at(last + 1))
            ++last;
        clearFormulasInRows(col, row, last);
        col->replaceValues(row, values.mid(row, last - row + 1));
        row = last + 1;
    }
}

//! The largest finite value; a masked cell counts only where there is no other one.
class NormalizeMax
{
public:
    void add(const Column *col, const std::function<bool(int)> &use)
    {
        QVector<bool> masked(col->rowCount(), false);
        for (const Interval<int> &i : col->maskedIntervals()) {
            for (int row = qMax(0, i.start()); row <= i.end() && row < masked.size(); ++row)
                masked[row] = true;
        }
        for (int row = 0; row < masked.size(); ++row) {
            if (col->isInvalid(row) || !use(row))
                continue;
            const double v = col->valueAt(row);
            double &max = masked.at(row) ? d_masked : d_unmasked;
            if (std::isfinite(v) && !(v <= max))
                max = v;
        }
    }
    //! NaN without any finite value
    double value() const { return std::isnan(d_unmasked) ? d_masked : d_unmasked; }

private:
    double d_masked = std::numeric_limits<double>::quiet_NaN();
    double d_unmasked = std::numeric_limits<double>::quiet_NaN();
};
} // namespace

void Table::normalizeColumns(QList<Column *> cols)
{
    if (!d_view)
        return;

    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: normalize column(s)").arg(name()));
    foreach (Column *col, cols) {
        if (col->dataType() != SciDAVis::TypeDouble)
            continue;
        const int n = col->rowCount();
        NormalizeMax found;
        found.add(col, [](int) { return true; });
        const double max = found.value();
        if (std::isnan(max) || max == 0.0) // nothing to scale / avoid division by zero
            continue;
        QVector<qreal> results(n);
        QVector<bool> write(n, false);
        for (int row = 0; row < n; row++) {
            if (col->isInvalid(row))
                continue; // empty cells stay empty
            results[row] = col->valueAt(row) / max;
            write[row] = true;
        }
        normalizeReplaceRowRuns(col, results, write);
    }
    endMacro();
    RESET_CURSOR;
}

void Table::normalizeSelectedColumns()
{
    if (!hasColumnSelection())
        return;
    normalizeColumns(d_view->selectedColumns());
}

void Table::normalizeSelection()
{
    if (!d_view)
        return;

    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: normalize selection").arg(name()));
    NormalizeMax found; // of the selected cells
    foreach (Column *col_ptr, d_view->selectedColumns()) {
        int col = columnIndex(col_ptr);
        if (col_ptr->dataType() != SciDAVis::TypeDouble)
            continue;
        found.add(col_ptr, [&](int row) { return d_view->isCellSelected(row, col); });
    }
    const double max = found.value();

    if (!std::isnan(max) && max != 0.0) // avoid division by zero
    {
        foreach (Column *col_ptr, d_view->selectedColumns()) {
            int col = columnIndex(col_ptr);
            if (col_ptr->dataType() != SciDAVis::TypeDouble)
                continue;
            // Only the column's own rows: sizing this by the table's rowCount() appended zeros
            // to shorter columns.
            const int n = col_ptr->rowCount();
            QVector<qreal> results(n);
            QVector<bool> write(n, false);
            for (int row = 0; row < n; row++) {
                if (!d_view->isCellSelected(row, col) || col_ptr->isInvalid(row))
                    continue;
                results[row] = col_ptr->valueAt(row) / max;
                write[row] = true;
            }
            normalizeReplaceRowRuns(col_ptr, results, write);
        }
    }
    endMacro();
    RESET_CURSOR;
}

void Table::sortSelectedColumns()
{
    if (!hasColumnSelection())
        return;
    QList<Column *> cols = d_view->selectedColumns();
    sortDialog(cols);
}

void Table::statisticsOnSelectedColumns()
{
#ifdef LEGACY_CODE_0_2_x
    // TODO: this is only an ugly hack for 0.2.0
    emit requestColumnStatistics();
#endif
}

void Table::statisticsOnSelectedRows()
{
#ifdef LEGACY_CODE_0_2_x
    // TODO: this is only an ugly hack for 0.2.0
    emit requestRowStatistics();
#endif
}

void Table::insertEmptyRows()
{
    if (!d_view)
        return;
    int first = d_view->firstSelectedRow();
    int last = d_view->lastSelectedRow();
    int count, current = first;

    if (first < 0)
        return;

    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: insert empty rows(s)").arg(name()));
    while (current <= last) {
        current = first + 1;
        while (current <= last && d_view->isRowSelected(current))
            current++;
        count = current - first;
        insertRows(first, count);
        current += count;
        last += count;
        while (current <= last && !d_view->isRowSelected(current))
            current++;
        first = current;
    }
    endMacro();
    RESET_CURSOR;
}

void Table::removeSelectedRows()
{
    if (!d_view)
        return;

    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: remove selected rows(s)").arg(name()));
    // Remove from the bottom up so earlier removals do not shift the row indices of the
    // intervals that are still to be removed (multi-interval selections deleted wrong rows).
    QList<Interval<int>> rowIntervals = d_view->selectedRows().intervals();
    std::sort(rowIntervals.begin(), rowIntervals.end(),
              [](const Interval<int> &a, const Interval<int> &b) { return a.start() > b.start(); });
    for (int k = 0; k < rowIntervals.size(); ++k)
        removeRows(rowIntervals.at(k).start(), rowIntervals.at(k).size());
    endMacro();
    RESET_CURSOR;
}

void Table::clearSelectedCells()
{
    if (!d_view)
        return;
    int first = d_view->firstSelectedRow();
    // because this is not marked constant, we'd better call it.
    d_view->lastSelectedRow();
    if (first < 0)
        return;

    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: clear selected cell(s)").arg(name()));
    QList<Column *> list = d_view->selectedColumns();
    const bool formulaMode = d_view->formulaModeActive();
    foreach (Column *col_ptr, list) {
        const int colIdx = columnIndex(col_ptr);
        const int rows = col_ptr->rowCount();
        // Walk the *actually selected* cells of this column (not the union of the selected rows
        // of all columns, which erased unselected cells for non-rectangular selections) and
        // build one run per contiguous block, never beyond the column's own length.
        QList<Interval<int>> runs;
        int runStart = -1;
        for (int r = 0; r <= rows; ++r) {
            const bool sel = (r < rows) && d_view->isCellSelected(r, colIdx);
            if (sel && runStart < 0)
                runStart = r;
            else if (!sel && runStart >= 0) {
                runs.append(Interval<int>(runStart, r - 1));
                runStart = -1;
            }
        }
        // bottom-up so that removing a trailing run cannot shift the remaining ones
        for (int k = runs.size() - 1; k >= 0; --k) {
            const Interval<int> i = runs.at(k);
            if (formulaMode) {
                col_ptr->setFormula(i, QString());
                continue;
            }
            // A column with formulas keeps its length: a formula that reached the end of a
            // shortened column would fill the cleared cells again.
            const bool shorten = i.end() == rows - 1 && col_ptr->formulaIntervals().isEmpty();
            clearFormulasInRows(col_ptr, i.start(), i.end());
            if (shorten) {
                for (int r = i.start(); r <= i.end(); ++r)
                    setMixedCellTextWithUndo(col_ptr, r, QString());
                col_ptr->removeRows(i.start(), i.size());
            } else if (col_ptr->columnMode() == SciDAVis::ColumnMode::Text) {
                QStringList empties;
                for (int j = 0; j < i.size(); j++)
                    empties << QString();
                col_ptr->replaceTexts(i.start(), empties);
            } else {
                for (int r = i.start(); r <= i.end(); ++r)
                    setMixedCellTextWithUndo(col_ptr, r, QString());
                col_ptr->setInvalid(i, true);
            }
        }
        if (!formulaMode) {
            const int lastSel = d_view->lastSelectedRow();
            for (int r = qMax(0, first); r <= lastSel; ++r) {
                if (d_view->isCellSelected(r, colIdx) && hasMixedCellText(col_ptr, r))
                    setMixedCellTextWithUndo(col_ptr, r, QString());
            }
        }
    }
    endMacro();
    RESET_CURSOR;
}

void Table::editTypeAndFormatOfSelectedColumns()
{
    if (!d_view)
        return;
    d_view->showControlTypeTab();
}

void Table::editDescriptionOfCurrentColumn()
{
    if (!d_view)
        return;
    d_view->showControlDescriptionTab();
}

void Table::editColumnLabelsAndFormula()
{
    int col = -1;
    if (d_view)
        col = d_view->firstSelectedColumn(false);
    if (col < 0 && currentColumn())
        col = columnIndex(currentColumn());
    if (col < 0 && columnCount() > 0)
        col = 0;
    emit requestColumnPropertiesDialog(col);
}

void Table::addRows()
{
    if (!d_view)
        return;
    WAIT_CURSOR;
    int count = d_view->selectedRowCount(false);
    if (!canGrowTo(qint64(rowCount()) + count, columnCount())) {
        RESET_CURSOR;
        return;
    }
    beginMacro(QObject::tr("%1: add %2 rows(s)").arg(name()).arg(count));
    exec(new TableSetNumberOfRowsCmd(d_table_private, rowCount() + count));
    endMacro();
    RESET_CURSOR;
}

bool Table::fillProjectMenu(QMenu *menu)
{
    menu->setTitle(tr("&Table"));

    QMenu *submenuSetAs = new QMenu(tr("S&et Column(s) As"), menu);
    submenuSetAs->addAction(action_set_as_x);
    submenuSetAs->addAction(action_set_as_y);
    submenuSetAs->addAction(action_set_as_z);
    submenuSetAs->addSeparator();
    submenuSetAs->addAction(action_set_as_xerr);
    submenuSetAs->addAction(action_set_as_yerr);
    submenuSetAs->addSeparator();
    submenuSetAs->addAction(action_set_as_none);
    menu->addMenu(submenuSetAs);
    menu->addSeparator();

    QMenu *submenuFill = new QMenu(tr("Fi&ll Selection with"), menu);
    submenuFill->addAction(action_fill_row_numbers);
    submenuFill->addAction(action_fill_random);
    menu->addMenu(submenuFill);
    menu->addSeparator();

    // customMenu() refills the same project menu on every Table activation: keep one connection.
    connect(menu, SIGNAL(aboutToShow()), this, SLOT(adjustActionNames()), Qt::UniqueConnection);
    menu->addAction(action_edit_column_labels_formula);
    menu->addAction(action_toggle_comments);
    menu->addAction(action_toggle_tabbar);
    menu->addAction(action_formula_mode);
    menu->addAction(action_edit_description);
    menu->addAction(action_type_format);
    menu->addSeparator();
    menu->addAction(action_clear_table);
    menu->addAction(action_clear_masks);
    menu->addAction(action_sort_table);
    menu->addAction(action_reimport_source);
    menu->addSeparator();
    menu->addAction(action_set_formula);
    menu->addAction(action_recalculate);
    menu->addSeparator();
    menu->addAction(action_add_column);
    menu->addAction(action_dimensions_dialog);
    menu->addSeparator();
    menu->addAction(action_find_replace);
    menu->addAction(action_go_to_cell);

    auto *flt = ensureTableLangFilter(this);
    flt->trackProjectTitleMenu(menu);
    flt->trackSetAsSubmenu(submenuSetAs);
    flt->trackFillSubmenu(submenuFill);
    retranslateStrings();

    ModernUiTheme::upgradeMenuIcons(menu);
    return true;
}

bool Table::fillProjectToolBar(QToolBar *bar)
{
    bar->addAction(action_dimensions_dialog);
    bar->addAction(action_add_column);
    bar->addAction(action_statistics_columns);
    bar->addAction(action_statistics_rows);

    return true;
}

QMenu *Table::createContextMenu() const
{
    QMenu *menu = AbstractPart::createContextMenu();
    Q_ASSERT(menu);
    menu->addSeparator();

    // TODO
    // Export to ASCII
    // Print --> maybe should go to AbstractPart::createContextMenu()
    // ----
    // Rename --> AbstractAspect::createContextMenu(); maybe call this "Properties" and include
    // changing comment/caption spec Duplicate --> AbstractPart::createContextMenu() Hide/Show -->
    // Do we need hiding of views (in addition to minimizing)? How do we avoid confusion with hiding
    // of Aspects? Activate ? Resize --> AbstractPart::createContextMenu()

    ModernUiTheme::upgradeMenuIcons(menu);
    return menu;
}

void Table::createActions()
{
    // selection related actions
    action_cut_selection = new QAction(IconLoader::duotoneIcon("cut"), tr("Cu&t"), this);
    actionManager()->addAction(action_cut_selection, "cut_selection");

    action_copy_selection = new QAction(IconLoader::duotoneIcon("copy"), tr("&Copy"), this);
    actionManager()->addAction(action_copy_selection, "copy_selection");

    action_copy_with_headers =
            new QAction(IconLoader::duotoneIcon("copy"), tr("Copy with &Headers"), this);
    actionManager()->addAction(action_copy_with_headers, "copy_with_headers");

    action_paste_into_selection =
            new QAction(IconLoader::duotoneIcon("paste"), tr("Past&e"), this);
    actionManager()->addAction(action_paste_into_selection, "paste_into_selection");

    action_paste_into_selection_transposed =
            new QAction(IconLoader::duotoneIcon("paste"), tr("Paste transposed"), this);
    actionManager()->addAction(action_paste_into_selection_transposed, "paste_into_selection_transposed");

    action_fill_down =
            new QAction(IconLoader::duotoneIcon("row-numbers"), tr("Fill &Down"), this);
    actionManager()->addAction(action_fill_down, "fill_down");

    action_find_replace =
            new QAction(IconLoader::duotoneIcon("find"), tr("Find and &Replace..."), this);
    actionManager()->addAction(action_find_replace, "find_replace");
    action_mask_selection =
            new QAction(IconLoader::duotoneIcon("mask-points"), tr("&Mask", "mask selection"), this);
    actionManager()->addAction(action_mask_selection, "mask_selection");

    action_unmask_selection = new QAction(IconLoader::duotoneIcon("unmask-points"),
                                          tr("&Unmask", "unmask selection"), this);
    actionManager()->addAction(action_unmask_selection, "unmask_selection");

    action_set_formula =
            new QAction(IconLoader::duotoneIcon("formula"), tr("Assign &Formula"), this);
    action_set_formula->setShortcut(tr("Alt+Q"));
    actionManager()->addAction(action_set_formula, "set_formula");

    action_clear_selection = new QAction(IconLoader::duotoneIcon("clear"),
                                         tr("Cle&ar", "clear selection"), this);
    actionManager()->addAction(action_clear_selection, "clear_selection");

    action_recalculate =
            new QAction(IconLoader::duotoneIcon("recalc-now"), tr("Recalculate"), this);
    action_recalculate->setShortcut(tr("Ctrl+Return"));
    actionManager()->addAction(action_recalculate, "recalculate");

    action_fill_row_numbers =
            new QAction(IconLoader::duotoneIcon("row-numbers"), tr("Row Numbers"), this);
    actionManager()->addAction(action_fill_row_numbers, "fill_row_numbers");

    action_fill_random =
            new QAction(IconLoader::duotoneIcon("random-numbers"), tr("Random Values"), this);
    actionManager()->addAction(action_fill_random, "fill_random");

    // table related actions
    action_toggle_comments = new QAction(IconLoader::duotoneIcon("new-table"),
                                         tr("Show/Hide comments"), this);
    actionManager()->addAction(action_toggle_comments, "toggle_comments");

    action_toggle_tabbar = new QAction(IconLoader::duotoneIcon("settings"),
                                       tr("Show/Hide Controls"), this);
    actionManager()->addAction(action_toggle_tabbar, "toggle_tabbar");

    action_formula_mode = new QAction(IconLoader::duotoneIcon("formula"),
                                      tr("Formula Edit Mode"), this);
    action_formula_mode->setCheckable(true);
    actionManager()->addAction(action_formula_mode, "formula_mode");

    action_select_all =
            new QAction(IconLoader::duotoneIcon("table-drawer"), tr("Select All"), this);
    actionManager()->addAction(action_select_all, "select_all");

    action_add_column =
            new QAction(IconLoader::duotoneIcon("add-column"), tr("Add C&olumn"), this);
    action_add_column->setToolTip(tr("append a new column to the table"));
    actionManager()->addAction(action_add_column, "add_column");

    action_clear_table = new QAction(IconLoader::duotoneIcon("clear"),
                                     tr("Clear Table"), this);
    actionManager()->addAction(action_clear_table, "clear_table");

    action_export_to_TeX =
            new QAction(IconLoader::duotoneIcon("export-pdf"), tr("Export to TeX..."), this);
    actionManager()->addAction(action_export_to_TeX, "export_to_TeX");

    action_reimport_source = new QAction(IconLoader::duotoneIcon("recalc-now"),
                                         tr("Re-&import from Source"), this);
    action_reimport_source->setEnabled(!d_import_source_path.isEmpty());
    actionManager()->addAction(action_reimport_source, "reimport_source");

    action_clear_masks =
            new QAction(IconLoader::duotoneIcon("unmask-points"), tr("Clear Masks"), this);
    actionManager()->addAction(action_clear_masks, "clear_masks");

    action_sort_table =
            new QAction(IconLoader::duotoneIcon("sort-table"), tr("&Sort Table"), this);
    actionManager()->addAction(action_sort_table, "sort_table");

    action_go_to_cell =
            new QAction(IconLoader::duotoneIcon("find"), tr("&Go to Cell"), this);
    actionManager()->addAction(action_go_to_cell, "go_to_cell");

    action_dimensions_dialog = new QAction(IconLoader::duotoneIcon("table-dimensions"),
                                           tr("Dimensio&ns", "table size"), this);
    action_dimensions_dialog->setToolTip(tr("change the table size"));
    actionManager()->addAction(action_dimensions_dialog, "dimensions_dialog");

    // column related actions
    action_insert_columns = new QAction(IconLoader::duotoneIcon("add-column"),
                                        tr("&Insert Empty Columns"), this);
    actionManager()->addAction(action_insert_columns, "insert_columns");

    action_remove_columns = new QAction(IconLoader::duotoneIcon("delete"),
                                        tr("Remo&ve Columns"), this);
    actionManager()->addAction(action_remove_columns, "remove_columns");

    action_clear_columns = new QAction(IconLoader::duotoneIcon("clear"),
                                       tr("Clea&r Columns"), this);
    actionManager()->addAction(action_clear_columns, "clear_columns");

    action_add_columns = new QAction(IconLoader::duotoneIcon("add-column"),
                                     tr("&Add Columns"), this);
    actionManager()->addAction(action_add_columns, "add_columns");

    action_set_as_x = new QAction(IconLoader::duotoneIcon("set_as_x"), tr("X", "plot designation"), this);
    actionManager()->addAction(action_set_as_x, "set_as_x");

    action_set_as_y = new QAction(IconLoader::duotoneIcon("set_as_y"), tr("Y", "plot designation"), this);
    actionManager()->addAction(action_set_as_y, "set_as_y");

    action_set_as_z = new QAction(IconLoader::duotoneIcon("set_as_z"), tr("Z", "plot designation"), this);
    actionManager()->addAction(action_set_as_z, "set_as_z");

    action_set_as_xerr = new QAction(IconLoader::duotoneIcon("error-bars"),
                                     tr("X Error", "plot designation"), this);
    actionManager()->addAction(action_set_as_xerr, "set_as_xerr");

    action_set_as_yerr = new QAction(IconLoader::duotoneIcon("error-bars"),
                                     tr("Y Error", "plot designation"), this);
    actionManager()->addAction(action_set_as_yerr, "set_as_yerr");

    action_set_as_none =
            new QAction(IconLoader::duotoneIcon("set_as_none"), tr("None", "plot designation"), this);
    actionManager()->addAction(action_set_as_none, "set_as_none");

    action_normalize_columns = new QAction(IconLoader::duotoneIcon("curve-normalize"),
                                           tr("&Normalize Columns"), this);
    actionManager()->addAction(action_normalize_columns, "normalize_columns");

    action_normalize_selection = new QAction(IconLoader::duotoneIcon("curve-normalize"),
                                             tr("&Normalize Selection"), this);
    actionManager()->addAction(action_normalize_selection, "normalize_selection");

    action_sort_columns =
            new QAction(IconLoader::duotoneIcon("sort-table"), tr("&Sort Columns"), this);
    actionManager()->addAction(action_sort_columns, "sort_columns");

    action_statistics_columns =
            new QAction(IconLoader::duotoneIcon("col-stats"), tr("Column Statisti&cs"), this);
    action_statistics_columns->setToolTip(tr("statistics on columns"));
    actionManager()->addAction(action_statistics_columns, "statistics_columns");

    action_type_format = new QAction(IconLoader::duotoneIcon("settings"),
                                     tr("Change &Type && Format"), this);
    actionManager()->addAction(action_type_format, "type_format");

    action_edit_description = new QAction(IconLoader::duotoneIcon("text-label"),
                                          tr("Edit Column &Description"), this);
    actionManager()->addAction(action_edit_description, "edit_description");
    action_edit_column_labels_formula = new QAction(
            IconLoader::duotoneIcon("text-label"),
            tr("Edit Column Labels && Formula (Long Name / Units / F(x))..."), this);
    actionManager()->addAction(action_edit_column_labels_formula, "edit_column_labels_formula");

    // row related actions
    action_insert_rows = new QAction(IconLoader::duotoneIcon("new-table"),
                                     tr("&Insert Empty Rows"), this);
    actionManager()->addAction(action_insert_rows, "insert_rows");

    action_remove_rows = new QAction(IconLoader::duotoneIcon("delete"),
                                     tr("Remo&ve Rows"), this);
    actionManager()->addAction(action_remove_rows, "remove_rows");

    action_clear_rows = new QAction(IconLoader::duotoneIcon("clear"),
                                    tr("Clea&r Rows"), this);
    actionManager()->addAction(action_clear_rows, "clear_rows");

    action_add_rows =
            new QAction(IconLoader::duotoneIcon("new-table"), tr("&Add Rows"), this);
    actionManager()->addAction(action_add_rows, "add_rows");

    action_statistics_rows =
            new QAction(IconLoader::duotoneIcon("row-stats"), tr("Row Statisti&cs"), this);
    action_statistics_rows->setToolTip(tr("statistics on rows"));
    actionManager()->addAction(action_statistics_rows, "statistics_rows");

    ensureTableLangFilter(this);
}

void Table::connectActions()
{
    connect(action_cut_selection, SIGNAL(triggered()), this, SLOT(cutSelection()));
    connect(action_copy_selection, SIGNAL(triggered()), this, SLOT(copySelection()));
    connect(action_copy_with_headers, SIGNAL(triggered()), this, SLOT(copySelectionWithHeaders()));
    connect(action_paste_into_selection, SIGNAL(triggered()), this, SLOT(pasteIntoSelection()));
    connect(action_paste_into_selection_transposed, SIGNAL(triggered()), this, SLOT(pasteIntoSelectionTransposed()));
    connect(action_fill_down, SIGNAL(triggered()), this, SLOT(fillSelectionDown()));
    connect(action_find_replace, SIGNAL(triggered()), this, SLOT(showFindReplaceDialog()));
    connect(action_mask_selection, SIGNAL(triggered()), this, SLOT(maskSelection()));
    connect(action_unmask_selection, SIGNAL(triggered()), this, SLOT(unmaskSelection()));
    connect(action_set_formula, SIGNAL(triggered()), this, SLOT(setFormulaForSelection()));
    connect(action_clear_selection, SIGNAL(triggered()), this, SLOT(clearSelectedCells()));
    connect(action_recalculate, SIGNAL(triggered()), this, SLOT(recalculateSelectedCells()));
    connect(action_fill_row_numbers, SIGNAL(triggered()), this,
            SLOT(fillSelectedCellsWithRowNumbers()));
    connect(action_fill_random, SIGNAL(triggered()), this,
            SLOT(fillSelectedCellsWithRandomNumbers()));
    connect(action_select_all, SIGNAL(triggered()), this, SLOT(selectAll()));
    connect(action_add_column, &QAction::triggered, this, [this]() {
        if (canGrowTo(rowCount(), qint64(columnCount()) + 1))
            addColumn();
    });
    connect(action_clear_table, SIGNAL(triggered()), this, SLOT(clear()));

    // Export to TeX
    connect(action_export_to_TeX, SIGNAL(triggered()), this, SLOT(showTeXTableExportDialog()));
    connect(action_reimport_source, SIGNAL(triggered()), this, SLOT(reimportFromSource()));

    connect(action_clear_masks, SIGNAL(triggered()), this, SLOT(clearMasks()));
    connect(action_sort_table, SIGNAL(triggered()), this, SLOT(sortTable()));
    connect(action_go_to_cell, SIGNAL(triggered()), this, SLOT(goToCell()));
    connect(action_dimensions_dialog, SIGNAL(triggered()), this, SLOT(dimensionsDialog()));
    connect(action_insert_columns, SIGNAL(triggered()), this, SLOT(insertEmptyColumns()));
    connect(action_remove_columns, SIGNAL(triggered()), this, SLOT(removeSelectedColumns()));
    connect(action_clear_columns, SIGNAL(triggered()), this, SLOT(clearSelectedColumns()));
    connect(action_add_columns, SIGNAL(triggered()), this, SLOT(addColumns()));
    connect(action_set_as_x, SIGNAL(triggered()), this, SLOT(setSelectedColumnsAsX()));
    connect(action_set_as_y, SIGNAL(triggered()), this, SLOT(setSelectedColumnsAsY()));
    connect(action_set_as_z, SIGNAL(triggered()), this, SLOT(setSelectedColumnsAsZ()));
    connect(action_set_as_xerr, SIGNAL(triggered()), this, SLOT(setSelectedColumnsAsXError()));
    connect(action_set_as_yerr, SIGNAL(triggered()), this, SLOT(setSelectedColumnsAsYError()));
    connect(action_set_as_none, SIGNAL(triggered()), this, SLOT(setSelectedColumnsAsNone()));
    connect(action_normalize_columns, SIGNAL(triggered()), this, SLOT(normalizeSelectedColumns()));
    connect(action_normalize_selection, SIGNAL(triggered()), this, SLOT(normalizeSelection()));
    connect(action_sort_columns, SIGNAL(triggered()), this, SLOT(sortSelectedColumns()));
    connect(action_statistics_columns, SIGNAL(triggered()), this,
            SLOT(statisticsOnSelectedColumns()));
    connect(action_type_format, SIGNAL(triggered()), this,
            SLOT(editTypeAndFormatOfSelectedColumns()));
    connect(action_edit_description, SIGNAL(triggered()), this,
            SLOT(editDescriptionOfCurrentColumn()));
    connect(action_edit_column_labels_formula, SIGNAL(triggered()), this,
            SLOT(editColumnLabelsAndFormula()));
    connect(action_insert_rows, SIGNAL(triggered()), this, SLOT(insertEmptyRows()));
    connect(action_remove_rows, SIGNAL(triggered()), this, SLOT(removeSelectedRows()));
    connect(action_clear_rows, SIGNAL(triggered()), this, SLOT(clearSelectedCells()));
    connect(action_add_rows, SIGNAL(triggered()), this, SLOT(addRows()));
    connect(action_statistics_rows, SIGNAL(triggered()), this, SLOT(statisticsOnSelectedRows()));
}

void Table::addActionsToView()
{
    if (!d_view)
        return;
    auto *flt = ensureTableLangFilter(this);
    flt->viewObj = d_view.data();
    d_view->removeEventFilter(flt);
    d_view->installEventFilter(flt);

    connect(action_toggle_comments, SIGNAL(triggered()), d_view, SLOT(toggleComments()));
    connect(action_toggle_tabbar, SIGNAL(triggered()), d_view, SLOT(toggleControlTabBar()));
    connect(action_formula_mode, SIGNAL(toggled(bool)), d_view, SLOT(activateFormulaMode(bool)));

    d_view->addAction(action_cut_selection);
    d_view->addAction(action_copy_selection);
    d_view->addAction(action_copy_with_headers);
    d_view->addAction(action_paste_into_selection);
    d_view->addAction(action_paste_into_selection_transposed);
    d_view->addAction(action_fill_down);
    d_view->addAction(action_find_replace);
    d_view->addAction(action_mask_selection);
    d_view->addAction(action_unmask_selection);
    d_view->addAction(action_set_formula);
    d_view->addAction(action_clear_selection);
    d_view->addAction(action_recalculate);
    d_view->addAction(action_fill_row_numbers);
    d_view->addAction(action_fill_random);
    d_view->addAction(action_toggle_comments);
    d_view->addAction(action_toggle_tabbar);
    d_view->addAction(action_formula_mode);
    d_view->addAction(action_select_all);
    d_view->addAction(action_add_column);
    d_view->addAction(action_clear_table);
    d_view->addAction(action_export_to_TeX);
    d_view->addAction(action_reimport_source);
    d_view->addAction(action_clear_masks);
    d_view->addAction(action_sort_table);
    d_view->addAction(action_go_to_cell);
    d_view->addAction(action_dimensions_dialog);
    d_view->addAction(action_insert_columns);
    d_view->addAction(action_remove_columns);
    d_view->addAction(action_clear_columns);
    d_view->addAction(action_add_columns);
    d_view->addAction(action_set_as_x);
    d_view->addAction(action_set_as_y);
    d_view->addAction(action_set_as_z);
    d_view->addAction(action_set_as_xerr);
    d_view->addAction(action_set_as_yerr);
    d_view->addAction(action_set_as_none);
    d_view->addAction(action_normalize_columns);
    d_view->addAction(action_normalize_selection);
    d_view->addAction(action_sort_columns);
    d_view->addAction(action_statistics_columns);
    d_view->addAction(action_type_format);
    d_view->addAction(action_edit_description);
    d_view->addAction(action_edit_column_labels_formula);
    d_view->addAction(action_insert_rows);
    d_view->addAction(action_remove_rows);
    d_view->addAction(action_clear_rows);
    d_view->addAction(action_add_rows);
    d_view->addAction(action_statistics_rows);
}

void Table::translateActionsStrings()
{
    action_cut_selection->setText(tr("Cu&t"));
    action_copy_selection->setText(tr("&Copy"));
    action_copy_with_headers->setText(tr("Copy with &Headers"));
    action_paste_into_selection->setText(tr("Past&e"));
    action_paste_into_selection_transposed->setText(tr("Paste transposed"));
    action_fill_down->setText(tr("Fill &Down"));
    action_find_replace->setText(tr("Find and &Replace..."));
    action_mask_selection->setText(tr("&Mask", "mask selection"));
    action_unmask_selection->setText(tr("&Unmask", "unmask selection"));
    action_clear_masks->setText(tr("Clear Masks"));
    action_set_formula->setText(tr("Assign &Formula"));
    action_clear_selection->setText(tr("Cle&ar", "clear selection"));
    action_recalculate->setText(tr("Recalculate"));
    action_fill_row_numbers->setText(tr("Row Numbers"));
    action_fill_random->setText(tr("Random Values"));
    action_formula_mode->setText(tr("Formula Edit Mode"));
    action_select_all->setText(tr("Select All"));
    action_add_column->setText(tr("Add C&olumn"));
    action_clear_table->setText(tr("Clear Table"));
    action_export_to_TeX->setText(tr("Export to TeX..."));
    action_reimport_source->setText(tr("Re-&import from Source"));
    action_sort_table->setText(tr("&Sort Table"));
    action_go_to_cell->setText(tr("&Go to Cell"));
    action_dimensions_dialog->setText(tr("Dimensio&ns", "table size"));
    action_insert_columns->setText(tr("&Insert Empty Columns"));
    action_remove_columns->setText(tr("Remo&ve Columns"));
    action_clear_columns->setText(tr("Clea&r Columns"));
    action_add_columns->setText(tr("&Add Columns"));
    action_set_as_x->setText(tr("X", "plot designation"));
    action_set_as_y->setText(tr("Y", "plot designation"));
    action_set_as_z->setText(tr("Z", "plot designation"));
    action_set_as_xerr->setText(tr("X Error", "plot designation"));
    action_set_as_yerr->setText(tr("Y Error", "plot designation"));
    action_set_as_none->setText(tr("None", "plot designation"));
    action_normalize_columns->setText(tr("&Normalize Columns"));
    action_normalize_selection->setText(tr("&Normalize Selection"));
    action_sort_columns->setText(tr("&Sort Columns"));
    action_statistics_columns->setText(tr("Column Statisti&cs"));
    action_type_format->setText(tr("Change &Type && Format"));
    action_edit_description->setText(tr("Edit Column &Description"));
    action_edit_column_labels_formula->setText(
            tr("Edit Column Labels && Formula (Long Name / Units / F(x))..."));
    action_insert_rows->setText(tr("&Insert Empty Rows"));
    action_remove_rows->setText(tr("Remo&ve Rows"));
    action_clear_rows->setText(tr("Clea&r Rows"));
    action_add_rows->setText(tr("&Add Rows"));
    action_statistics_rows->setText(tr("Row Statisti&cs"));
    action_add_column->setToolTip(tr("append a new column to the table"));
    action_dimensions_dialog->setToolTip(tr("change the table size"));
    action_statistics_columns->setToolTip(tr("statistics on columns"));
    action_statistics_rows->setToolTip(tr("statistics on rows"));
    if (d_view) {
        adjustActionNames();
    } else {
        action_toggle_comments->setText(tr("Show/Hide comments"));
        action_toggle_tabbar->setText(tr("Show/Hide Controls"));
    }
}

void Table::retranslateStrings()
{
    translateActionsStrings();
    adjustActionNames();
    if (auto *f = findChild<TableLangChangeFilter *>(QStringLiteral("_tg_table_lang_flt"),
                                                     Qt::FindDirectChildrenOnly)) {
        f->retranslateTrackedMenus();
    }
}
void Table::showTableViewContextMenu(const QPoint &pos)
{
    if (!d_view)
        return;
    QMenu context_menu;

    // TODO: Does undo/redo really be belong into a context menu?
    //	context_menu.addAction(undoAction(&context_menu));
    //	context_menu.addAction(redoAction(&context_menu));

    if (d_plot_menu) {
        context_menu.addMenu(d_plot_menu);
        context_menu.addSeparator();
    }

    TableView::populateAddToGraphMenu(&context_menu, qobject_cast<::Table *>(d_view.data()),
                                      d_view.data(), true);
    context_menu.addSeparator();

    createSelectionMenu(&context_menu);
    context_menu.addSeparator();
    createTableMenu(&context_menu);
    context_menu.addSeparator();

    context_menu.exec(pos);
}

void Table::showTableViewColumnContextMenu(const QPoint &pos)
{
    if (!d_view)
        return;
    QMenu context_menu;

    // TODO: Does undo/redo really be belong into a context menu?
    //	context_menu.addAction(undoAction(&context_menu));
    //	context_menu.addAction(redoAction(&context_menu));

    if (d_plot_menu) {
        context_menu.addMenu(d_plot_menu);
        context_menu.addSeparator();
    }

    createColumnMenu(&context_menu);
    context_menu.addSeparator();

    context_menu.exec(pos);
}

void Table::showTableViewRowContextMenu(const QPoint &pos)
{
    if (!d_view)
        return;
    QMenu context_menu;

    // TODO: Does undo/redo really be belong into a context menu?
    //	context_menu.addAction(undoAction(&context_menu));
    //	context_menu.addAction(redoAction(&context_menu));

    createRowMenu(&context_menu);

    context_menu.exec(pos);
}

void Table::showTeXTableExportDialog()
{
    TeXTableExportDialog export_Dialog;

    export_Dialog.setFileMode(QFileDialog::AnyFile);
    export_Dialog.setNameFilter("*.tex");

    // Set the default file name by the name of the table
    export_Dialog.selectFile(name());

    export_Dialog.exec();

    if (export_Dialog.result() == QDialog::Accepted) {
        if (export_Dialog.selectedFiles().isEmpty())
            return;
        // Get file name
        QString fileName = export_Dialog.selectedFiles().first();

        // Add file extension if not already present
        const QString ext = export_Dialog.selectedNameFilter().remove(0, 1);
        if (!ext.isEmpty() && !fileName.endsWith(ext, Qt::CaseInsensitive)) {
            fileName += ext;
            // the dialog asked for the name without the extension only
            if (QFile::exists(fileName)
                && SafeModal::question(
                           d_view, tr("Overwrite file?"),
                           tr("A file called: <p><b>%1</b><p>already exists. Do you want to "
                              "overwrite it?")
                                   .arg(fileName),
                           QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                        != QMessageBox::Yes)
                return;
        }

        // Get TeX table settings
        TeXTableSettings tex_settings = export_Dialog.tex_TableSettings();

        // Export to TeX table
        export_to_TeX(fileName, tex_settings);
    }
}

bool Table::export_to_TeX(QString fileName, TeXTableSettings &tex_settings)
{

    WAIT_CURSOR;

    const auto failed = [&]() {
        QApplication::restoreOverrideCursor();
        SafeModal::critical(0, tr("TeX Export Error"),
                            tr("Could not write to file: <br><h4>%1</h4><p>Please verify that "
                               "you have the right to write to this location!")
                                    .arg(fileName));
        return false;
    };
    // (an existing file is replaced once everything is written)
    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly))
        return failed();

    QList<Column *> columns_list;
    int first_row_index = 0;
    int last_row_index = -1;

    // (the current cell alone is no selection: the whole table is written)
    const bool selection = d_view && d_view->selectedColumnCount() != 0
            && (d_view->selectedColumnCount() > 1
                || d_view->firstSelectedRow() != d_view->lastSelectedRow());
    if (selection) {
        // Get selected columns
        for (int i = 0; i < columnCount(); i++) {
            if (d_view->isColumnSelected(i))
                columns_list << column(i);
        }

        // Get the first and last selected row index
        first_row_index = d_view->firstSelectedRow();
        last_row_index = d_view->lastSelectedRow();
    } else {
        // Get all columns
        for (int i = 0; i < columnCount(); i++)
            columns_list << column(i);

        // Get the first and last row index
        first_row_index = 0;
        last_row_index = rowCount() - 1;
    }

    // Get the TeX column alignment
    char cl_alignment = 'c';
    if (tex_settings.columnsAlignment() == ALIGN_LEFT)
        cl_alignment = 'l';
    else if (tex_settings.columnsAlignment() == ALIGN_RIGHT)
        cl_alignment = 'r';

    QTextStream out(&file);
    out.setCodec("UTF-8");
    // Names and texts as LaTeX prints them: '%' would comment out the rest of the row
    const auto escaped = [](const QString &text) {
        QString s;
        for (const QChar ch : text) {
            if (QStringLiteral("%_&#${}").contains(ch))
                s += QLatin1Char('\\') + ch;
            else if (ch == QLatin1Char('\\'))
                s += QLatin1String("\\textbackslash{}");
            else if (ch == QLatin1Char('~'))
                s += QLatin1String("\\textasciitilde{}");
            else if (ch == QLatin1Char('^'))
                s += QLatin1String("\\textasciicircum{}");
            else
                s += (ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) ? QLatin1Char(' ') : ch;
        }
        return s;
    };

    // Check whether the TeX table should have caption
    if (tex_settings.with_caption())
        out << "\\begin{table} \n \\caption{" << escaped(name()) << "}\n";

    // begin tabular with all parameters
    out << QString("\\begin{tabular}{|*{") + QString().setNum(columns_list.count()) + ("}{")
                    + QString(cl_alignment) + QString("|}}\n");
    out << "\\hline \n";

    // Check if export with table labels
    if (tex_settings.with_labels()) {
        // Get the columns labes
        QStringList columns_labels;
        foreach (Column *col, columns_list)
            columns_labels << escaped(col->name());
        out << columns_labels.join(" & ") << "\\\\ \\hline \n";
    }

    // Export TeX table content
    QStringList str_row;
    if (first_row_index >= 0 && last_row_index >= first_row_index) {
        for (int row_index = first_row_index; row_index <= last_row_index; row_index++) {
            if (selection && !d_view->isRowSelected(row_index))
                continue; // between two selected blocks
            str_row.clear();
            foreach (Column *col, columns_list) {
                // a text left in a numeric column is shown in place of the missing number
                const bool textLeft = col->columnMode() == SciDAVis::ColumnMode::Numeric
                        && col->isInvalid(row_index);
                str_row << escaped(textLeft ? mixedCellText(col, row_index)
                                            : col->asStringColumn()->textAt(row_index));
            }
            out << str_row.join(" & ") << " \\\\ \\hline \n ";
        }
    }

    out << "\\end{tabular} \n";

    if (tex_settings.with_caption())
        out << "\\end{table} \n";

    out.flush();
    if (out.status() != QTextStream::Ok || !file.commit())
        return failed();

    RESET_CURSOR;

    return true;
}

QMenu *Table::createSelectionMenu(QMenu *append_to)
{
    QMenu *menu = append_to;
    if (!menu)
        menu = new QMenu();

    QMenu *submenu = new QMenu(tr("Fi&ll Selection with"), menu);
    submenu->addAction(action_fill_down);
    submenu->addSeparator();
    submenu->addAction(action_fill_row_numbers);
    submenu->addAction(action_fill_random);
    menu->addMenu(submenu);
    menu->addSeparator();

    menu->addAction(action_cut_selection);
    menu->addAction(action_copy_selection);
    menu->addAction(action_copy_with_headers);
    menu->addAction(action_paste_into_selection);
    menu->addAction(action_paste_into_selection_transposed);
    menu->addAction(action_fill_down);
    menu->addAction(action_clear_selection);
    menu->addSeparator();
    menu->addAction(action_find_replace);
    menu->addSeparator();
    menu->addAction(action_mask_selection);
    menu->addAction(action_unmask_selection);
    menu->addSeparator();
    menu->addAction(action_normalize_selection);
    menu->addSeparator();
    menu->addAction(action_set_formula);
    menu->addAction(action_recalculate);
    menu->addSeparator();
    auto *flt = ensureTableLangFilter(this);
    flt->trackFillSubmenu(submenu);
    if (append_to)
        flt->watchMenu(append_to);
    retranslateStrings();
    ModernUiTheme::upgradeMenuIcons(menu);

    return menu;
}

QMenu *Table::createColumnMenu(QMenu *append_to)
{
    QMenu *menu = append_to;
    if (!menu)
        menu = new QMenu();

    TableView::populateAddToGraphMenu(menu, qobject_cast<::Table *>(d_view.data()),
                                      d_view.data(), true);
    menu->addSeparator();

    menu->addAction(action_edit_column_labels_formula);
    menu->addAction(action_copy_with_headers);
    menu->addSeparator();

    QMenu *submenuSetAs = new QMenu(tr("S&et Column(s) As"), menu);
    submenuSetAs->addAction(action_set_as_x);
    submenuSetAs->addAction(action_set_as_y);
    submenuSetAs->addAction(action_set_as_z);
    submenuSetAs->addSeparator();
    submenuSetAs->addAction(action_set_as_xerr);
    submenuSetAs->addAction(action_set_as_yerr);
    submenuSetAs->addSeparator();
    submenuSetAs->addAction(action_set_as_none);
    menu->addMenu(submenuSetAs);
    menu->addSeparator();

    QMenu *submenuFill = new QMenu(tr("Fi&ll Selection with"), menu);
    submenuFill->addAction(action_fill_row_numbers);
    submenuFill->addAction(action_fill_random);
    menu->addMenu(submenuFill);
    menu->addSeparator();

    menu->addAction(action_insert_columns);
    menu->addAction(action_remove_columns);
    menu->addAction(action_clear_columns);
    menu->addAction(action_add_columns);
    menu->addSeparator();

    menu->addAction(action_normalize_columns);
    menu->addAction(action_sort_columns);
    menu->addSeparator();

    menu->addAction(action_edit_description);
    menu->addAction(action_type_format);
    connect(menu, SIGNAL(aboutToShow()), this, SLOT(adjustActionNames()), Qt::UniqueConnection);
    menu->addAction(action_toggle_comments);
    menu->addSeparator();

    menu->addAction(action_statistics_columns);
    auto *flt = ensureTableLangFilter(this);
    flt->trackSetAsSubmenu(submenuSetAs);
    flt->trackFillSubmenu(submenuFill);
    if (append_to)
        flt->watchMenu(append_to);
    retranslateStrings();
    ModernUiTheme::upgradeMenuIcons(menu);

    return menu;
}

QMenu *Table::createTableMenu(QMenu *append_to)
{
    QMenu *menu = append_to;
    if (!menu)
        menu = new QMenu();

    connect(menu, SIGNAL(aboutToShow()), this, SLOT(adjustActionNames()), Qt::UniqueConnection);
    QPointer<QAction> reimportAct(action_reimport_source);
    connect(menu, &QMenu::aboutToShow, this, [this, reimportAct]() {
        if (reimportAct)
            reimportAct->setEnabled(!d_import_source_path.isEmpty());
    });
    menu->addAction(action_edit_column_labels_formula);
    menu->addAction(action_toggle_comments);
    menu->addAction(action_toggle_tabbar);
    menu->addAction(action_formula_mode);
    menu->addSeparator();
    menu->addAction(action_select_all);
    menu->addAction(action_clear_table);
    menu->addAction(action_export_to_TeX);
    menu->addAction(action_clear_masks);
#ifndef LEGACY_CODE_0_2_x
    menu->addAction(action_sort_table);
#endif
    menu->addAction(action_reimport_source);
    menu->addSeparator();
    menu->addAction(action_add_column);
    menu->addSeparator();
    menu->addAction(action_find_replace);
    menu->addAction(action_go_to_cell);
    if (append_to)
        ensureTableLangFilter(this)->watchMenu(append_to);
    retranslateStrings();
    ModernUiTheme::upgradeMenuIcons(menu);

    return menu;
}

QMenu *Table::createRowMenu(QMenu *append_to)
{
    QMenu *menu = append_to;
    if (!menu)
        menu = new QMenu();

    menu->addAction(action_insert_rows);
    menu->addAction(action_remove_rows);
    menu->addAction(action_clear_rows);
    menu->addAction(action_add_rows);
    menu->addSeparator();
    QMenu *submenu = new QMenu(tr("Fi&ll Selection with"), menu);
    submenu->addAction(action_fill_row_numbers);
    submenu->addAction(action_fill_random);
    menu->addMenu(submenu);
    menu->addSeparator();
    menu->addAction(action_statistics_rows);
    auto *flt = ensureTableLangFilter(this);
    flt->trackFillSubmenu(submenu);
    if (append_to)
        flt->watchMenu(append_to);
    retranslateStrings();
    ModernUiTheme::upgradeMenuIcons(menu);

    return menu;
}

void Table::goToCell()
{
    if (!d_view)
        return;
    bool ok;
    QPointer<Table> self(this);

    int col = SafeModal::getInt(0, tr("Go to Cell"), tr("Enter column"), 1, 1, columnCount(), 1,
                                &ok);
    if (!self || !ok)
        return;

    int row = SafeModal::getInt(0, tr("Go to Cell"), tr("Enter row"), 1, 1, rowCount(), 1, &ok);
    if (!self || !ok || !d_view)
        return;

    d_view->goToCell(row - 1, col - 1);
}

void Table::dimensionsDialog()
{
    Ui::DimensionsDialog ui;
    QDialog dialog;
    ui.setupUi(&dialog);
    dialog.setWindowTitle(tr("Set Table Dimensions"));
    ui.columnsSpinBox->setValue(columnCount());
    ui.rowsSpinBox->setValue(rowCount());
    connect(ui.buttonBox, SIGNAL(rejected()), &dialog, SLOT(reject()));
    connect(ui.buttonBox, SIGNAL(accepted()), &dialog, SLOT(accept()));

    if (dialog.exec() && canGrowTo(ui.rowsSpinBox->value(), ui.columnsSpinBox->value())) {
        setColumnCount(ui.columnsSpinBox->value());
        setRowCount(ui.rowsSpinBox->value());
    }
}

void Table::rewriteFormulaColumnPositions(const QHash<int, int> &oldToNewColIdx,
                                          const QSet<int> &removedOldColIndices, int oldColCount,
                                          const QHash<int, QString> &insertedNamesAtNewIdx)
{
    if (oldColCount <= 0)
        return;

    auto isUpperAlphaName = [](const QString &s) {
        if (s.isEmpty())
            return false;
        for (const QChar ch : s) {
            if (ch < QLatin1Char('A') || ch > QLatin1Char('Z'))
                return false;
        }
        return true;
    };
    auto isDigitName = [](const QString &s) {
        if (s.isEmpty())
            return false;
        for (const QChar ch : s) {
            if (ch < QLatin1Char('0') || ch > QLatin1Char('9'))
                return false;
        }
        return true;
    };
    auto letterIndex = [](const QString &s) -> qint64 {
        qint64 idx = 0;
        for (const QChar ch : s) {
            idx = idx * 26 + (ch.unicode() - QLatin1Char('A').unicode() + 1);
            if (idx > 1000000)
                break;
        }
        return idx;
    };
    auto digitIndex = [](const QString &s) -> qint64 {
        bool ok = false;
        const qint64 v = s.toLongLong(&ok);
        return ok ? v : 0;
    };
    auto tableUsesStyle = [&](bool (*styleOf)(const QString &),
                              qint64 (*indexOf)(const QString &)) -> bool {
        int styled = 0;
        bool posLike = false;
        for (int i = 0; i < oldColCount; ++i) {
            const Column *c = d_table_private.column(i);
            if (c && styleOf(c->name())) {
                ++styled;
                const qint64 idx = indexOf(c->name());
                if (idx >= 1 && idx <= 2 * qint64(oldColCount))
                    posLike = true;
            }
        }
        return posLike && (2 * styled >= oldColCount);
    };

    const bool usesAlphaPosStyle = tableUsesStyle(isUpperAlphaName, letterIndex);
    const bool usesDigitPosStyle = tableUsesStyle(isDigitName, digitIndex);

    // The column names after the operation (removed columns gone, moved columns at their new
    // index, inserted columns with their names). A positional reference is read by Table::column()
    // after the operation: an exact short name wins, and the reading is refused when half of the
    // columns carry position-like names. Both can change with the operation (D1-03).
    const int postColCount = oldToNewColIdx.size() + insertedNamesAtNewIdx.size();
    QVector<QString> postNames(qMax(0, postColCount));
    for (auto it = oldToNewColIdx.constBegin(); it != oldToNewColIdx.constEnd(); ++it) {
        const Column *c = d_table_private.column(it.key());
        if (c && it.value() >= 0 && it.value() < postNames.size())
            postNames[it.value()] = c->name();
    }
    for (auto it = insertedNamesAtNewIdx.constBegin(); it != insertedNamesAtNewIdx.constEnd();
         ++it) {
        if (it.key() >= 0 && it.key() < postNames.size())
            postNames[it.key()] = it.value();
    }
    auto postUsesStyle = [&](bool (*styleOf)(const QString &),
                             qint64 (*indexOf)(const QString &)) -> bool {
        int styled = 0;
        bool posLike = false;
        for (const QString &nm : postNames) {
            if (styleOf(nm)) {
                ++styled;
                const qint64 idx = indexOf(nm);
                if (idx >= 1 && idx <= 2 * qint64(postColCount))
                    posLike = true;
            }
        }
        return posLike && (2 * styled >= postColCount);
    };
    const bool postUsesAlphaPosStyle = postUsesStyle(isUpperAlphaName, letterIndex);
    const bool postUsesDigitPosStyle = postUsesStyle(isDigitName, digitIndex);
    // The column (index after the operation) that a key read as a position before the
    // operation names after it; -1 when it names none.
    auto postPositionalTarget = [&](const QString &key, bool quoted) -> int {
        for (int i = 0; i < postNames.size(); ++i) {
            if (postNames.at(i) == key)
                return i;
        }
        qint64 oneBased = 0;
        if (isUpperAlphaName(key)) {
            if (postUsesAlphaPosStyle)
                return -1;
            oneBased = letterIndex(key);
        } else if (isDigitName(key)) {
            if (postUsesDigitPosStyle && quoted)
                return -1;
            oneBased = digitIndex(key);
        }
        return (oneBased >= 1 && oneBased <= postColCount) ? int(oneBased) - 1 : -1;
    };

    auto findOldColByExactShort = [&](const QString &name) -> int {
        for (int i = 0; i < oldColCount; ++i) {
            const Column *c = d_table_private.column(i);
            if (c && c->name() == name)
                return i;
        }
        return -1;
    };
    auto findOldColByLongOrCI = [&](const QString &name) -> int {
        for (int i = 0; i < oldColCount; ++i) {
            const Column *c = d_table_private.column(i);
            if (c && !c->longName().isEmpty() && c->longName() == name)
                return i;
        }
        // Unambiguous case-insensitive short, then long name match
        int ciIdx = -1;
        int ciCount = 0;
        for (int i = 0; i < oldColCount; ++i) {
            const Column *c = d_table_private.column(i);
            if (c && c->name().compare(name, Qt::CaseInsensitive) == 0) {
                ciIdx = i;
                ++ciCount;
            }
        }
        if (ciCount == 1)
            return ciIdx;
        if (ciCount > 1)
            return -2;
        for (int i = 0; i < oldColCount; ++i) {
            const Column *c = d_table_private.column(i);
            if (c && !c->longName().isEmpty()
                && c->longName().compare(name, Qt::CaseInsensitive) == 0) {
                ciIdx = i;
                ++ciCount;
            }
        }
        if (ciCount == 1)
            return ciIdx;
        if (ciCount > 1)
            return -2;
        return -1;
    };

    auto decodeQuoted = [](const QString &qStr) -> QString {
        const QString inner = qStr.mid(1, qStr.size() - 2);
        QString out;
        out.reserve(inner.size());
        for (int i = 0; i < inner.size(); ++i) {
            const QChar ch = inner.at(i);
            if (ch == QLatin1Char('\\') && i + 1 < inner.size()
                && (inner.at(i + 1) == QLatin1Char('\\')
                    || inner.at(i + 1) == QLatin1Char('"'))) {
                out.append(inner.at(++i));
            } else {
                out.append(ch);
            }
        }
        return out;
    };
    auto decodePathSegment = [](const QString &rawSeg) -> QString {
        QString out;
        out.reserve(rawSeg.size());
        for (int i = 0; i < rawSeg.size(); ++i) {
            const QChar ch = rawSeg.at(i);
            if (ch == QLatin1Char('\\') && i + 1 < rawSeg.size()
                && (rawSeg.at(i + 1) == QLatin1Char('\\')
                    || rawSeg.at(i + 1) == QLatin1Char('"')
                    || rawSeg.at(i + 1) == QLatin1Char('/'))) {
                out.append(rawSeg.at(++i));
            } else {
                out.append(ch);
            }
        }
        return out;
    };
    auto encodeQuoted = [](const QString &raw) -> QString {
        QString esc = raw;
        esc.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
        esc.replace(QLatin1Char('"'), QLatin1String("\\\""));
        return QLatin1Char('"') + esc + QLatin1Char('"');
    };
    const QString thisName = name();
    const QString thisPath = path();
    auto matchesThisTableName = [&](const QString &tableName) -> bool {
        if (tableName.isEmpty() || thisName.isEmpty())
            return false;
        if (tableName == thisName)
            return true;
        if (tableName.contains(QLatin1Char('/')) && !thisPath.isEmpty()) {
            return thisPath == tableName
                    || thisPath.endsWith(QLatin1Char('/') + tableName);
        }
        return false;
    };

    enum class TokenRewriteKind { Unchanged, Rewritten, Deleted };
    // byName: the argument takes a column name (col(), column(), cell(), Cell(), a quoted
    // tablecol() column); false for the index-only functions (column_(), cell_(), wcol(), an
    // unquoted tablecol() index), whose positions cannot collide with a name.
    // newTokenIsName: set when *newTokenOut is the real column name (to be quoted).
    auto resolveColTokenChange = [&](const QString &key, bool quoted, bool byName,
                                     QString *newTokenOut,
                                     bool *newTokenIsName) -> TokenRewriteKind {
        if (newTokenIsName)
            *newTokenIsName = false;
        // Match Table::column() priority: (1) exact short -> (2) positional -> (3) long / CI
        const int exactShortIdx = findOldColByExactShort(key);
        if (exactShortIdx >= 0) {
            if (removedOldColIndices.contains(exactShortIdx)
                && (isUpperAlphaName(key) || isDigitName(key)))
                return TokenRewriteKind::Deleted;
            return TokenRewriteKind::Unchanged;
        }

        // Positional resolution (when not matched by exact short name)
        int oldPosIdx = -1;
        bool isAlphaPos = false;
        if (isUpperAlphaName(key) && !usesAlphaPosStyle) {
            const qint64 oneBased = letterIndex(key);
            if (oneBased >= 1 && oneBased <= oldColCount) {
                oldPosIdx = int(oneBased) - 1;
                isAlphaPos = true;
            }
        } else if (isDigitName(key) && (!usesDigitPosStyle || !quoted)) {
            const qint64 oneBased = digitIndex(key);
            if (oneBased >= 1 && oneBased <= oldColCount) {
                oldPosIdx = int(oneBased) - 1;
                isAlphaPos = false;
            }
        }
        if (oldPosIdx >= 0) {
            if (removedOldColIndices.contains(oldPosIdx))
                return TokenRewriteKind::Deleted;

            const int newIdx = oldToNewColIdx.value(oldPosIdx, oldPosIdx);
            if (!byName) {
                if (newIdx == oldPosIdx)
                    return TokenRewriteKind::Unchanged;
                if (newTokenOut)
                    *newTokenOut = isAlphaPos ? originColumnLetter(newIdx)
                                              : QString::number(newIdx + 1);
                return TokenRewriteKind::Rewritten;
            }
            // Read the same way after the operation: nothing to change.
            if (newIdx == oldPosIdx && postPositionalTarget(key, quoted) == newIdx)
                return TokenRewriteKind::Unchanged;

            // The reference now names the column by its real name: the letter or number of its
            // new position can be the short name of another column (a default-named column
            // inserted before it), or the table can start to name its columns in that style so
            // that positions are no longer read (D1-03).
            const Column *target = d_table_private.column(oldPosIdx);
            const QString targetName = target ? target->name() : QString();
            if (!targetName.isEmpty() && !targetName.contains(QLatin1Char('/'))) {
                if (newTokenOut)
                    *newTokenOut = targetName;
                if (newTokenIsName)
                    *newTokenIsName = true;
                return TokenRewriteKind::Rewritten;
            }
            if (newIdx == oldPosIdx)
                return TokenRewriteKind::Unchanged;
            if (newTokenOut)
                *newTokenOut = isAlphaPos ? originColumnLetter(newIdx) : QString::number(newIdx + 1);
            return TokenRewriteKind::Rewritten;
        }

        const int namedIdx = findOldColByLongOrCI(key);
        if (namedIdx >= 0) {
            if (removedOldColIndices.contains(namedIdx)
                && (isUpperAlphaName(key) || isDigitName(key)))
                return TokenRewriteKind::Deleted;
            return TokenRewriteKind::Unchanged;
        }
        return TokenRewriteKind::Unchanged;
    };

    auto rewriteColToken = [&](const QString &rawArg, bool isBareIdent, bool isSelfTarget,
                               bool allowCrossTablePath, bool byName) -> QString {
        int leadLen = 0;
        while (leadLen < rawArg.size() && rawArg.at(leadLen).isSpace())
            ++leadLen;
        int trailLen = 0;
        while (trailLen < rawArg.size() - leadLen
               && rawArg.at(rawArg.size() - 1 - trailLen).isSpace())
            ++trailLen;
        const QString leadWs = rawArg.left(leadLen);
        const QString trailWs = rawArg.right(trailLen);
        const QString trimmed = rawArg.mid(leadLen, rawArg.size() - leadLen - trailLen);
        if (trimmed.isEmpty())
            return rawArg;

        const bool quoted = !isBareIdent && trimmed.size() >= 2
                && trimmed.startsWith(QLatin1Char('"')) && trimmed.endsWith(QLatin1Char('"'));
        const QString rawInner = quoted ? trimmed.mid(1, trimmed.size() - 2) : QString();
        const QString key = quoted ? decodeQuoted(trimmed) : trimmed;
        if (key.isEmpty())
            return rawArg;

        if (quoted && rawInner.contains(QLatin1Char('/'))) {
            const QString pathKey = decodePathSegment(rawInner);
            if (isSelfTarget
                && (findOldColByExactShort(pathKey) >= 0 || findOldColByExactShort(key) >= 0
                    || findOldColByLongOrCI(pathKey) >= 0 || findOldColByLongOrCI(key) >= 0)) {
                return rawArg;
            }
            if (!allowCrossTablePath)
                return rawArg;
            int slash = -1;
            for (int si = rawInner.size() - 1; si >= 0; --si) {
                if (rawInner.at(si) != QLatin1Char('/'))
                    continue;
                int backslashes = 0;
                for (int bi = si - 1; bi >= 0 && rawInner.at(bi) == QLatin1Char('\\'); --bi)
                    ++backslashes;
                if (backslashes % 2 == 0) {
                    slash = si;
                    break;
                }
            }
            if (slash >= 0) {
                if (slash == 0 || slash + 1 >= rawInner.size())
                    return rawArg;
                const QString rawTablePrefix = rawInner.left(slash);
                const QString logicalTable = decodePathSegment(rawTablePrefix);
                if (!matchesThisTableName(logicalTable))
                    return rawArg;
                const QString rawColKey = rawInner.mid(slash + 1);
                const QString colKey = decodePathSegment(rawColKey);
                QString newToken;
                const TokenRewriteKind kind =
                        resolveColTokenChange(colKey, true, byName, &newToken, nullptr);
                if (kind == TokenRewriteKind::Unchanged)
                    return rawArg;
                if (kind == TokenRewriteKind::Deleted) {
                    const QString deletedText = QStringLiteral("__deleted_col_%1__").arg(key);
                    return leadWs + encodeQuoted(deletedText) + trailWs;
                }
                // Keep rawTablePrefix intact so path-escaped "\/" stays "\/" and "\\" stays "\\".
                QString escapedNewToken = newToken;
                escapedNewToken.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
                escapedNewToken.replace(QLatin1Char('"'), QLatin1String("\\\""));
                escapedNewToken.replace(QLatin1Char('/'), QLatin1String("\\/"));
                const QString updatedRaw = rawTablePrefix + QLatin1Char('/') + escapedNewToken;
                return leadWs + QLatin1Char('"') + updatedRaw + QLatin1Char('"') + trailWs;
            }
            // No unescaped '/' (e.g., "T\/B"): fall through to same-table lookup.
        }

        if (!isSelfTarget)
            return rawArg;

        QString newToken;
        bool newTokenIsName = false;
        const TokenRewriteKind kind =
                resolveColTokenChange(key, quoted, byName, &newToken, &newTokenIsName);
        if (kind == TokenRewriteKind::Unchanged)
            return rawArg;
        if (kind == TokenRewriteKind::Deleted) {
            const QString deletedLit = encodeQuoted(QStringLiteral("__deleted_col_%1__").arg(key));
            return leadWs
                    + (isBareIdent ? (QStringLiteral("col(") + deletedLit + QLatin1Char(')'))
                                   : deletedLit)
                    + trailWs;
        }
        if (newTokenIsName) {
            const QString lit = encodeQuoted(newToken);
            return leadWs + (isBareIdent ? (QStringLiteral("col(") + lit + QLatin1Char(')')) : lit)
                    + trailWs;
        }
        return leadWs + (quoted ? encodeQuoted(newToken) : newToken) + trailWs;
    };

    auto rewriteExprForTable = [&](const QString &expr, bool isSelfTarget) -> QString {
        std::function<QString(const QString &)> rewriteExpr = [&](const QString &subExpr) -> QString {
            if (subExpr.isEmpty())
                return subExpr;
            QString out;
            out.reserve(subExpr.size());
            const int n = subExpr.size();
            int i = 0;
            QSet<QString> assignedVars;

            while (i < n) {
                const QChar c = subExpr.at(i);
                if (c == QLatin1Char('"')) {
                    const int s = i++;
                    while (i < n) {
                        if (subExpr.at(i) == QLatin1Char('\\') && i + 1 < n) {
                            i += 2;
                            continue;
                        }
                        if (subExpr.at(i++) == QLatin1Char('"'))
                            break;
                    }
                    out.append(subExpr.midRef(s, i - s));
                    continue;
                }
                if (c == QLatin1Char('#')) {
                    const int s = i;
                    while (i < n && subExpr.at(i) != QLatin1Char('\n'))
                        ++i;
                    out.append(subExpr.midRef(s, i - s));
                    continue;
                }
                if (c.isDigit()
                    || (c == QLatin1Char('.') && i + 1 < n && subExpr.at(i + 1).isDigit())) {
                    const int s = i;
                    while (i < n
                           && (subExpr.at(i).isDigit() || subExpr.at(i) == QLatin1Char('.')))
                        ++i;
                    if (i < n
                        && (subExpr.at(i) == QLatin1Char('e')
                            || subExpr.at(i) == QLatin1Char('E'))) {
                        int j = i + 1;
                        if (j < n
                            && (subExpr.at(j) == QLatin1Char('+')
                                || subExpr.at(j) == QLatin1Char('-')))
                            ++j;
                        if (j < n && subExpr.at(j).isDigit()) {
                            i = j;
                            while (i < n && subExpr.at(i).isDigit())
                                ++i;
                        }
                    }
                    out.append(subExpr.midRef(s, i - s));
                    continue;
                }
                if (c.isLetter() || c == QLatin1Char('_')) {
                    const int start = i++;
                    while (i < n
                           && (subExpr.at(i).isLetterOrNumber()
                               || subExpr.at(i) == QLatin1Char('_')))
                        ++i;
                    const QString ident = subExpr.mid(start, i - start);
                    int look = i;
                    while (look < n && subExpr.at(look).isSpace())
                        ++look;

                    if (look < n && subExpr.at(look) == QLatin1Char('(')) {
                        const bool isColFn = (ident == QLatin1String("col")
                                              || ident == QLatin1String("column")
                                              || ident == QLatin1String("column_")
                                              || ident == QLatin1String("wcol")
                                              || ident == QLatin1String("cell_"));
                        const bool isTableColFn = (ident == QLatin1String("tablecol")
                                                   || ident == QLatin1String("column__"));
                        const bool isLowerCell = (ident == QLatin1String("cell"));
                        const bool isCapCell = (ident == QLatin1String("Cell"));
                        if (isColFn || isTableColFn || isLowerCell || isCapCell) {
                            QStringList args;
                            QString cur;
                            int depth = 1;
                            int pos = look + 1;
                            int closePos = -1;
                            while (pos < n && depth > 0) {
                                const QChar ch = subExpr.at(pos);
                                if (ch == QLatin1Char('"')) {
                                    const int sStart = pos++;
                                    while (pos < n) {
                                        if (subExpr.at(pos) == QLatin1Char('\\') && pos + 1 < n) {
                                            pos += 2;
                                            continue;
                                        }
                                        if (subExpr.at(pos++) == QLatin1Char('"'))
                                            break;
                                    }
                                    cur.append(subExpr.midRef(sStart, pos - sStart));
                                    continue;
                                }
                                if (ch == QLatin1Char('(')) {
                                    ++depth;
                                    cur.append(ch);
                                } else if (ch == QLatin1Char(')')) {
                                    --depth;
                                    if (depth == 0) {
                                        closePos = pos;
                                        break;
                                    }
                                    cur.append(ch);
                                } else if (ch == QLatin1Char(',') && depth == 1) {
                                    args.append(cur);
                                    cur.clear();
                                } else {
                                    cur.append(ch);
                                }
                                ++pos;
                            }
                            if (closePos >= 0) {
                                args.append(cur);
                                if (isTableColFn && args.size() >= 2) {
                                    const QString tblArgTrim = args.at(0).trimmed();
                                    const bool tblQuoted = tblArgTrim.size() >= 2
                                            && tblArgTrim.startsWith(QLatin1Char('"'))
                                            && tblArgTrim.endsWith(QLatin1Char('"'));
                                    const QString tblName = tblQuoted
                                            ? decodePathSegment(
                                                    tblArgTrim.mid(1, tblArgTrim.size() - 2))
                                            : tblArgTrim;
                                    const bool targetsThis = matchesThisTableName(tblName);
                                    QStringList rewrittenArgs;
                                    rewrittenArgs.reserve(args.size());
                                    for (int ai = 0; ai < args.size(); ++ai) {
                                        if (ai == 1) {
                                            const QString a1 = args.at(ai).trimmed();
                                            const bool a1Quoted = a1.size() >= 2
                                                    && a1.startsWith(QLatin1Char('"'))
                                                    && a1.endsWith(QLatin1Char('"'));
                                            if (targetsThis)
                                                rewrittenArgs.append(rewriteColToken(
                                                        args.at(ai), false, true, false,
                                                        a1Quoted));
                                            else if (args.at(ai).contains(QLatin1Char('(')))
                                                rewrittenArgs.append(rewriteExpr(args.at(ai)));
                                            else
                                                rewrittenArgs.append(args.at(ai));
                                        } else {
                                            rewrittenArgs.append(rewriteExpr(args.at(ai)));
                                        }
                                    }
                                    out.append(ident);
                                    out.append(subExpr.midRef(i, look - i));
                                    out.append(QLatin1Char('('));
                                    out.append(rewrittenArgs.join(QLatin1Char(',')));
                                    out.append(QLatin1Char(')'));
                                    i = closePos + 1;
                                    continue;
                                }

                                int colArgIdx = -1;
                                if (isColFn && !args.isEmpty())
                                    colArgIdx = 0;
                                else if (isCapCell && args.size() == 2)
                                    colArgIdx = 1;
                                else if (isLowerCell && args.size() == 2)
                                    colArgIdx = args.at(0).trimmed().startsWith(QLatin1Char('"'))
                                            ? 0
                                            : 1;

                                if (colArgIdx >= 0) {
                                    QStringList rewrittenArgs;
                                    rewrittenArgs.reserve(args.size());
                                    // column_(), cell_() and wcol() take an index only
                                    const bool argByName = !(ident == QLatin1String("column_")
                                                             || ident == QLatin1String("cell_")
                                                             || ident == QLatin1String("wcol"));
                                    for (int ai = 0; ai < args.size(); ++ai) {
                                        if (ai == colArgIdx)
                                            rewrittenArgs.append(rewriteColToken(
                                                    args.at(ai), false, isSelfTarget, true,
                                                    argByName));
                                        else
                                            rewrittenArgs.append(rewriteExpr(args.at(ai)));
                                    }
                                    out.append(ident);
                                    out.append(subExpr.midRef(i, look - i));
                                    out.append(QLatin1Char('('));
                                    out.append(rewrittenArgs.join(QLatin1Char(',')));
                                    out.append(QLatin1Char(')'));
                                    i = closePos + 1;
                                    continue;
                                }
                            }
                        }
                        out.append(ident);
                        continue;
                    }

                    if (isSelfTarget && look < n && subExpr.at(look) == QLatin1Char('=')
                        && (look + 1 >= n || subExpr.at(look + 1) != QLatin1Char('='))) {
                        assignedVars.insert(ident);
                        out.append(ident);
                        continue;
                    }

                    if (isSelfTarget && !assignedVars.contains(ident)
                        && !isReservedFormulaName(ident)) {
                        out.append(rewriteColToken(ident, true, true, false, true));
                        continue;
                    }
                    out.append(ident);
                    continue;
                }
                out.append(c);
                ++i;
            }
            return out;
        };
        return rewriteExpr(expr);
    };

    auto rewriteTableFormulas = [&](Table *targetTable, int colLimit, bool isSelfTarget) {
        if (!targetTable)
            return;
        struct PendingFormulaEdit
        {
            Column *col = nullptr;
            Interval<int> iv;
            QString formula;
        };
        QVector<PendingFormulaEdit> edits;
        const int count = qMin(colLimit, targetTable->columnCount());
        for (int ci = 0; ci < count; ++ci) {
            if (isSelfTarget && removedOldColIndices.contains(ci))
                continue;
            Column *colObj = targetTable->d_table_private.column(ci);
            if (!colObj)
                continue;
            const QList<Interval<int>> intervals = colObj->formulaIntervals();
            for (const Interval<int> &iv : intervals) {
                const QString oldFormula = colObj->formula(iv.start());
                if (oldFormula.isEmpty())
                    continue;
                const QString newFormula = rewriteExprForTable(oldFormula, isSelfTarget);
                if (newFormula != oldFormula)
                    edits.push_back({ colObj, iv, newFormula });
            }
        }
        if (edits.isEmpty())
            return;

        if (isSelfTarget) {
            for (const PendingFormulaEdit &e : edits)
                e.col->setFormula(e.iv, e.formula);
            return;
        }

        ::Table *legacyTarget = qobject_cast<::Table *>(targetTable->d_view);
        const bool prevAutoGuard = legacyTarget ? legacyTarget->d_in_auto_recalc : false;
        if (legacyTarget)
            legacyTarget->d_in_auto_recalc = true;
        const bool separateMacro =
                targetTable->undoStack() && targetTable->undoStack() != undoStack();
        if (separateMacro) {
            targetTable->beginMacro(
                    QObject::tr("Update formula references to %1").arg(name()));
        }
        for (const PendingFormulaEdit &e : edits)
            e.col->setFormula(e.iv, e.formula);
        if (separateMacro)
            targetTable->endMacro();
        if (legacyTarget)
            legacyTarget->d_in_auto_recalc = prevAutoGuard;
    };

    rewriteTableFormulas(this, oldColCount, true);
    if (Project *proj = project()) {
        const QList<AbstractAspect *> allAspects = proj->descendantsThatInherit("future::Table");
        for (AbstractAspect *asp : allAspects) {
            Table *other = qobject_cast<Table *>(asp);
            if (other && other != this)
                rewriteTableFormulas(other, other->columnCount(), false);
        }
    }
}

void Table::moveColumn(int from, int to)
{
    const int nCols = columnCount();
    if (from < 0 || from >= nCols || to < 0 || to >= nCols)
        return;

    beginMacro(tr("%1: move column %2 from position %3 to %4.")
                       .arg(name())
                       .arg(d_table_private.column(from)->name())
                       .arg(from + 1)
                       .arg(to + 1));

    if (from != to) {
        QHash<int, int> oldToNew;
        oldToNew.reserve(nCols);
        for (int i = 0; i < nCols; ++i) {
            if (i == from)
                oldToNew.insert(i, to);
            else if (from < to && i > from && i <= to)
                oldToNew.insert(i, i - 1);
            else if (to < from && i >= to && i < from)
                oldToNew.insert(i, i + 1);
            else
                oldToNew.insert(i, i);
        }
        rewriteFormulaColumnPositions(oldToNew, {}, nCols);
    }

    // first in the macro, so that its undo() runs last, after the child move has been undone
    exec(new TableReconnectColumnCmd(d_table_private, from));
    moveChild(from, to);
    exec(new TableMoveColumnCmd(d_table_private, from, to));
    endMacro();
}

void Table::copy(Table *other)
{
    WAIT_CURSOR;
    beginMacro(QObject::tr("%1: copy %2").arg(name()).arg(other->name()));

    removeColumns(0, columnCount());
    setRowCount(other->rowCount());
    QList<Column *> columns;
    for (int i = 0; i < other->columnCount(); i++) {
        Column *src_col = other->column(i);
        Column *new_col = new Column(src_col->name(), src_col->columnMode());
        if (auto *srcD2S = dynamic_cast<Double2StringFilter *>(src_col->outputFilter())) {
            if (auto *dstD2S = dynamic_cast<Double2StringFilter *>(new_col->outputFilter())) {
                dstD2S->setNumericFormat(srcD2S->numericFormat());
                dstD2S->setNumDigits(srcD2S->numDigits());
                dstD2S->setDisplayOptions(srcD2S->isDefaultFormat(),
                                          srcD2S->isEngineeringNotation(),
                                          srcD2S->thousandsSeparator());
            }
        }
        if (auto *srcDT2S = dynamic_cast<DateTime2StringFilter *>(src_col->outputFilter())) {
            if (auto *dstDT2S = dynamic_cast<DateTime2StringFilter *>(new_col->outputFilter()))
                dstDT2S->setFormat(srcDT2S->format());
        }
        if (auto *srcS2DT = dynamic_cast<String2DateTimeFilter *>(src_col->inputFilter())) {
            if (auto *dstS2DT = dynamic_cast<String2DateTimeFilter *>(new_col->inputFilter()))
                dstS2DT->setFormat(srcS2DT->format());
        }
        if (src_col->columnMode() == SciDAVis::ColumnMode::DateTime) {
            if (auto *srcNDT = src_col->numericDateTimeBaseFilter()) {
                new_col->setColumnMode(SciDAVis::ColumnMode::DateTime,
                                       new NumericDateTimeBaseFilter(*srcNDT));
            }
        }
        new_col->copy(src_col);
        new_col->setPlotDesignation(src_col->plotDesignation());
        new_col->setLongName(src_col->longName());
        new_col->setUnits(src_col->units());
        new_col->setComment(src_col->comment());
        if (src_col->property("_tg_label_role").isValid())
            new_col->setProperty("_tg_label_role", src_col->property("_tg_label_role"));
        if (src_col->property("_tg_mixed_texts").isValid())
            new_col->setProperty("_tg_mixed_texts", src_col->property("_tg_mixed_texts"));
        QList<Interval<int>> masks = src_col->maskedIntervals();
        foreach (Interval<int> iv, masks)
            new_col->setMasked(iv);
        QList<Interval<int>> formulas = src_col->formulaIntervals();
        foreach (Interval<int> iv, formulas)
            new_col->setFormula(iv, src_col->formula(iv.start()));
        columns.append(new_col);
    }
    appendColumns(columns);
    setImportSource(other->importSourcePath(), other->importSourceSheet(),
                    other->importSourceSeparator(), other->importSourceEncoding(),
                    other->importSourceIgnoredLines(), other->importSourceUnitsRow(),
                    other->importSourceColumnCount(), other->importSourceNumericLocale(),
                    other->importSourceOptions());
    setCaptionSpec(other->captionSpec());
    setComment(other->comment());
    for (int i = 0; i < columnCount(); i++)
        setColumnWidth(i, other->columnWidth(i));
    if (d_view)
        d_view->rereadSectionSizes();

    endMacro();
    RESET_CURSOR;
}

int Table::colX(int col)
{
    for (int i = col - 1; i >= 0; i--) {
        if (column(i)->plotDesignation() == SciDAVis::X)
            return i;
    }
    int cols = columnCount();
    for (int i = col + 1; i < cols; i++) {
        if (column(i)->plotDesignation() == SciDAVis::X)
            return i;
    }
    return -1;
}

int Table::colY(int col)
{
    int cols = columnCount();

    if (column(col)->plotDesignation() == SciDAVis::xErr
        || column(col)->plotDesignation() == SciDAVis::yErr) {
        // look to the left first
        for (int i = col - 1; i >= 0; i--) {
            if (column(i)->plotDesignation() == SciDAVis::Y)
                return i;
        }
        for (int i = col + 1; i < cols; i++) {
            if (column(i)->plotDesignation() == SciDAVis::Y)
                return i;
        }
    } else {
        // look to the right first
        for (int i = col + 1; i < cols; i++) {
            if (column(i)->plotDesignation() == SciDAVis::Y)
                return i;
        }
        for (int i = col - 1; i >= 0; i--) {
            if (column(i)->plotDesignation() == SciDAVis::Y)
                return i;
        }
    }
    return -1;
}

void Table::setPlotMenu(QMenu *menu)
{
    d_plot_menu = menu;
}

void Table::sortDialog(QList<Column *> cols)
{
    if (cols.isEmpty())
        return;

    SortDialog *sortd = new future::SortDialog();
    sortd->setAttribute(Qt::WA_DeleteOnClose);
    connect(sortd, SIGNAL(sort(Column *, QList<Column *>, bool)), this,
            SLOT(sortColumns(Column *, QList<Column *>, bool)));
    sortd->setColumnsList(cols);
    sortd->exec();
}

namespace {

template <typename T, typename Cmp, typename Getter>
QVector<int> buildTypedSortPermutation(int rows, Cmp cmp, Getter getter)
{
    QVector<QPair<T, int>> pairs;
    pairs.reserve(rows);
    for (int r = 0; r < rows; ++r)
        pairs.append(qMakePair(getter(r), r));
    std::stable_sort(pairs.begin(), pairs.end(), cmp);
    QVector<int> perm(rows);
    for (int k = 0; k < rows; ++k)
        perm[k] = pairs.at(k).second;
    return perm;
}

template <typename Setter>
void applyContiguousTrueRuns(const QVector<bool> &flags, Setter setter)
{
    const int n = flags.size();
    int i = 0;
    while (i < n) {
        if (!flags.at(i)) {
            ++i;
            continue;
        }
        const int start = i;
        while (i < n && flags.at(i))
            ++i;
        setter(Interval<int>(start, i - 1));
    }
}

//! One flag per row 0..n-1 from a list of intervals. isInvalid(row) / isMasked(row) scan every
//! interval, so asking them row by row took rows x intervals steps.
QVector<bool> rowFlagsFromIntervals(const QList<Interval<int>> &intervals, int n)
{
    QVector<bool> flags(qMax(0, n), false);
    for (const Interval<int> &iv : intervals) {
        const int last = qMin(n - 1, iv.end());
        for (int k = qMax(0, iv.start()); k <= last; ++k)
            flags[k] = true;
    }
    return flags;
}

//! The runs of true flags, followed by the parts of `old` from row `bound` on (rows the sort
//! does not rewrite keep their state)
QList<Interval<int>> intervalsAfterSort(const QVector<bool> &flags, const QList<Interval<int>> &old,
                                        int bound)
{
    QList<Interval<int>> out;
    applyContiguousTrueRuns(flags, [&out](Interval<int> iv) { out.append(iv); });
    QList<Interval<int>> beyond;
    for (const Interval<int> &iv : old) {
        if (iv.end() >= bound)
            beyond.append(Interval<int>(qMax(bound, iv.start()), iv.end()));
    }
    std::sort(beyond.begin(), beyond.end(),
              [](const Interval<int> &a, const Interval<int> &b) { return a.start() < b.start(); });
    for (const Interval<int> &iv : beyond) {
        if (!out.isEmpty() && out.last().end() + 1 >= iv.start())
            out.last().setEnd(qMax(out.last().end(), iv.end()));
        else
            out.append(iv);
    }
    return out;
}

struct SortComparators
{
    static bool doubleLess(const QPair<double, int> &a, const QPair<double, int> &b)
    {
        const bool na = std::isnan(a.first);
        const bool nb = std::isnan(b.first);
        if (na != nb)
            return !na; // NaN / invalid always goes to the end
        if (na)
            return false;
        return a.first < b.first;
    }
    static bool doubleGreater(const QPair<double, int> &a, const QPair<double, int> &b)
    {
        const bool na = std::isnan(a.first);
        const bool nb = std::isnan(b.first);
        if (na != nb)
            return !na; // NaN / invalid always goes to the end
        if (na)
            return false;
        return a.first > b.first;
    }
    static bool stringLess(const QPair<QString, int> &a, const QPair<QString, int> &b)
    {
        const bool ea = a.first.isEmpty();
        const bool eb = b.first.isEmpty();
        if (ea != eb)
            return !ea; // empty / invalid always goes to the end
        if (ea)
            return false;
        return a.first < b.first;
    }
    static bool stringGreater(const QPair<QString, int> &a, const QPair<QString, int> &b)
    {
        const bool ea = a.first.isEmpty();
        const bool eb = b.first.isEmpty();
        if (ea != eb)
            return !ea; // empty / invalid always goes to the end
        if (ea)
            return false;
        return a.first > b.first;
    }
    // Date/time cells are wall-clock times: they are ordered by their date and time fields, not
    // by the instant. A clock time skipped when DST starts (02:30 on 2024-03-10 in New York) is
    // held with the offset before the gap, which is the instant of 03:30; by instant the rows
    // 02:00-02:59 tied with 03:00-03:59 and were interleaved with them.
    static bool wallClockLess(const QDateTime &a, const QDateTime &b)
    {
        const QDate da = a.date(), db = b.date();
        if (da != db)
            return da < db;
        return a.time() < b.time();
    }
    static bool dateTimeLess(const QPair<QDateTime, int> &a, const QPair<QDateTime, int> &b)
    {
        const bool ia = !a.first.isValid();
        const bool ib = !b.first.isValid();
        if (ia != ib)
            return !ia; // invalid / empty always goes to the end
        if (ia)
            return false;
        return wallClockLess(a.first, b.first);
    }
    static bool dateTimeGreater(const QPair<QDateTime, int> &a, const QPair<QDateTime, int> &b)
    {
        const bool ia = !a.first.isValid();
        const bool ib = !b.first.isValid();
        if (ia != ib)
            return !ia; // invalid / empty always goes to the end
        if (ia)
            return false;
        return wallClockLess(b.first, a.first);
    }
};

QVector<int> buildSortPermutation(const Column *keyCol, int rows, bool ascending)
{
    if (!keyCol || rows <= 0)
        return QVector<int>();
    const int keyRows = keyCol->rowCount();
    const QVector<bool> keyInvalid = rowFlagsFromIntervals(keyCol->invalidIntervals(), keyRows);
    switch (keyCol->dataType()) {
    case SciDAVis::TypeDouble:
        return buildTypedSortPermutation<double>(
                rows, ascending ? SortComparators::doubleLess : SortComparators::doubleGreater,
                [keyCol, keyRows, &keyInvalid](int r) {
                    return (r >= keyRows || keyInvalid.at(r))
                            ? std::numeric_limits<double>::quiet_NaN()
                            : keyCol->valueAt(r);
                });
    case SciDAVis::TypeQString:
        return buildTypedSortPermutation<QString>(
                rows, ascending ? SortComparators::stringLess : SortComparators::stringGreater,
                [keyCol, keyRows, &keyInvalid](int r) {
                    return (r >= keyRows || keyInvalid.at(r)) ? QString() : keyCol->textAt(r);
                });
    case SciDAVis::TypeQDateTime:
        return buildTypedSortPermutation<QDateTime>(
                rows, ascending ? SortComparators::dateTimeLess : SortComparators::dateTimeGreater,
                [keyCol, keyRows, &keyInvalid](int r) {
                    return (r >= keyRows || keyInvalid.at(r)) ? QDateTime()
                                                                  : keyCol->dateTimeAt(r);
                });
    default:
        return QVector<int>();
    }
}

//! The formula of a cell moves with its row, and so does a cell without one: a value entered in a
//! formula column would otherwise land on a row with a formula, which overwrites it.
void sortFormulas(Column *col, const QVector<int> &perm)
{
    const int n = perm.size();
    const QList<Interval<int>> oldIntervals = col->formulaIntervals();
    QVector<QString> oldFormulas(n);
    QList<Interval<int>> intervals;
    QStringList formulas;
    for (const Interval<int> &iv : oldIntervals) {
        const QString formula = col->formula(iv.start());
        for (int r = qMax(0, iv.start()); r <= iv.end() && r < n; ++r)
            oldFormulas[r] = formula;
    }
    bool changed = false;
    for (int k = 0; k < n; ++k) {
        const QString &formula = oldFormulas.at(perm.at(k));
        changed = changed || formula != oldFormulas.at(k);
        if (k > 0 && formula == formulas.last()) {
            intervals.last().setEnd(k);
        } else {
            intervals << Interval<int>(k, k);
            formulas << formula;
        }
    }
    if (!changed)
        return;
    for (const Interval<int> &iv : oldIntervals) { // rows the sort does not reach
        if (iv.end() >= n) {
            intervals << Interval<int>(qMax(n, iv.start()), iv.end());
            formulas << col->formula(iv.end());
        }
    }
    col->replaceFormulas(intervals, formulas);
}

void applySortPermutation(Column *col, const QVector<int> &perm)
{
    if (!col || perm.isEmpty())
        return;
    const int oldRows = col->rowCount();
    const int n = perm.size();
    int outRows = 0;
    for (int k = n - 1; k >= 0; --k) {
        if (perm.at(k) < oldRows) {
            outRows = k + 1;
            break;
        }
    }
    if (outRows <= 0)
        return;

    bool changed = (outRows != oldRows);
    if (!changed) {
        for (int k = 0; k < outRows; ++k) {
            if (perm.at(k) != k) {
                changed = true;
                break;
            }
        }
    }
    if (!changed)
        return;

    const QVector<bool> oldInvalid = rowFlagsFromIntervals(col->invalidIntervals(), oldRows);
    const QList<Interval<int>> oldMasks = col->maskedIntervals();
    const QVector<bool> oldMasked = rowFlagsFromIntervals(oldMasks, oldRows);
    QVector<bool> newInvalid(outRows, false);
    QVector<bool> newMasked(outRows, false);
    bool anyNewMasked = false;
    for (int k = 0; k < outRows; ++k) {
        const int src = perm.at(k);
        const bool inRange = (src >= 0 && src < oldRows);
        newInvalid[k] = !inRange || oldInvalid.at(src);
        const bool masked = inRange && oldMasked.at(src);
        newMasked[k] = masked;
        if (masked)
            anyNewMasked = true;
    }

    switch (col->dataType()) {
    case SciDAVis::TypeDouble: {
        QVector<qreal> sorted(outRows);
        for (int k = 0; k < outRows; ++k)
            sorted[k] = newInvalid.at(k) ? 0.0 : col->valueAt(perm.at(k));
        col->replaceValues(0, sorted);
        break;
    }
    case SciDAVis::TypeQString: {
        QStringList sorted;
        sorted.reserve(outRows);
        for (int k = 0; k < outRows; ++k)
            sorted.append(newInvalid.at(k) ? QString() : col->textAt(perm.at(k)));
        col->replaceTexts(0, sorted);
        break;
    }
    case SciDAVis::TypeQDateTime: {
        QList<QDateTime> sorted;
        sorted.reserve(outRows);
        for (int k = 0; k < outRows; ++k) {
            const QDateTime dt = newInvalid.at(k) ? QDateTime() : col->dateTimeAt(perm.at(k));
            if (!dt.isValid())
                newInvalid[k] = true;
            sorted.append(dt);
        }
        col->replaceDateTimes(0, sorted);
        break;
    }
    default:
        return;
    }

    // The empty cells and the masks of the sorted rows are set with one command per column
    // each, in the same macro. One setInvalid() / setMasked() per run of rows copied the whole
    // interval list for each command (and Undo restored it as often): sort and Undo grew with
    // the square of the rows when the sort scattered the masked rows (96 s and over 120 s for
    // 100000 rows with 50000 masked). Rows 0..outRows-1 were rewritten above; the rows the
    // sort does not rewrite keep their state.
    const QVariantMap oldMixed = Table::mixedCellTextsMap(col);
    if (!oldMixed.isEmpty()) {
        QVariantMap nextMixed = oldMixed;
        for (int r = 0; r < outRows; ++r)
            nextMixed.remove(QString::number(r));
        for (int k = 0; k < outRows; ++k) {
            const int src = perm.at(k);
            if (src >= 0 && src < outRows) {
                const QString txt = oldMixed.value(QString::number(src)).toString();
                if (!txt.isEmpty())
                    nextMixed.insert(QString::number(k), txt);
            }
        }
        if (nextMixed != oldMixed) {
            Table *owner = nullptr;
            if (AbstractAspect *p = col->parentAspect())
                owner = qobject_cast<Table *>(p);
            pushMixedTextsMapChange(owner, col, oldMixed, nextMixed);
        }
    }
    if (newInvalid.contains(true))
        col->replaceInvalidIntervals(
                intervalsAfterSort(newInvalid, col->invalidIntervals(), outRows));
    if (!oldMasks.isEmpty() || anyNewMasked)
        col->replaceMaskedIntervals(
                intervalsAfterSort(newMasked, oldMasks, qMax(oldRows, outRows)));
    sortFormulas(col, perm);
}

} // namespace

void Table::sortColumns(Column *leading, QList<Column *> cols, bool ascending)
{
    if (cols.isEmpty())
        return;

    WAIT_CURSOR;
    beginMacro(tr("%1: sort column(s)").arg(name()));

    // Every column is rewritten with the same row permutation. If a formula column were
    // recalculated as soon as one of its source columns is rewritten, it would already hold
    // the sorted order and then be permuted a second time when its own turn comes. Defer the
    // automatic dependent-column recalculation until all columns are permuted, then request it
    // once (still inside the macro, so Undo/Redo treat sort + recalculation as one step).
    ++d_formula_recalc_defer_depth;
    QSet<Column *> visited;
    if (leading == nullptr) {
        for (Column *col : cols) {
            if (!col || visited.contains(col))
                continue;
            visited.insert(col);
            const QVector<int> perm = buildSortPermutation(col, col->rowCount(), ascending);
            applySortPermutation(col, perm);
        }
    } else {
        int maxRows = leading->rowCount();
        for (Column *col : cols) {
            if (col)
                maxRows = qMax(maxRows, col->rowCount());
        }
        const QVector<int> perm = buildSortPermutation(leading, maxRows, ascending);
        for (Column *col : cols) {
            if (!col || visited.contains(col))
                continue;
            visited.insert(col);
            applySortPermutation(col, perm);
        }
    }
    if (d_formula_recalc_defer_depth == 1) {
        QVector<int> touched;
        for (Column *col : visited) {
            const int idx = columnIndex(col);
            if (idx >= 0)
                touched.append(idx);
        }
        std::sort(touched.begin(), touched.end());
        if (touched.isEmpty()) {
            --d_formula_recalc_defer_depth;
        } else {
            const int lastRow = qMax(0, rowCount() - 1);
            // One dataChanged() per contiguous run of sorted columns (normally a single run).
            // Defer formula recalc until the last run so all runs notify views once, then
            // recalculate formula columns including those inside the sorted range.
            for (int k = 0; k < touched.size();) {
                int end = k;
                while (end + 1 < touched.size() && touched.at(end + 1) == touched.at(end) + 1)
                    ++end;
                if (end + 1 >= touched.size()) {
                    --d_formula_recalc_defer_depth;
                    const QVariant prevIncludeChanged = property("_tg_recalc_include_changed");
                    setProperty("_tg_recalc_include_changed", true);
                    runAsCommand([&]() {
                        emit dataChanged(0, touched.at(k), lastRow, touched.at(end));
                    });
                    setProperty("_tg_recalc_include_changed", prevIncludeChanged);
                } else {
                    emit dataChanged(0, touched.at(k), lastRow, touched.at(end));
                }
                k = end + 1;
            }
        }
    } else {
        --d_formula_recalc_defer_depth;
    }
    endMacro();
    RESET_CURSOR;
} // end of sortColumns()

QIcon Table::icon() const
{
    return IconLoader::duotoneIcon("new-table");
}

QString Table::text(int row, int col)
{
    Column *col_ptr = column(col);
    if (!col_ptr)
        return QString();
    if (col_ptr->isInvalid(row)) {
        const QString mixed = mixedCellText(col_ptr, row);
        return mixed;
    }

    AbstractSimpleFilter *out_fltr = col_ptr->outputFilter();
    out_fltr->input(0, col_ptr);
    return out_fltr->output(0)->textAt(row);
}

void Table::selectAll()
{
    if (!d_view)
        return;
    d_view->selectAll();
}

void Table::handleModeChange(const AbstractColumn *col)
{
    Column *c = const_cast<Column *>(static_cast<const Column *>(col));
    if (c && c->columnMode() != SciDAVis::ColumnMode::Numeric && !::Table::isUndoRedoReplaying())
        clearMixedCellTexts(c);
    int index = columnIndex(c);
    if (index != -1)
        d_table_private.updateHorizontalHeader(index, index, true);
}

void Table::handleDescriptionChange(const AbstractAspect *aspect)
{
    // a name, comment or format change touches only the label of this column
    int index = columnIndex(static_cast<const Column *>(aspect));
    if (index != -1)
        d_table_private.updateHorizontalHeader(index, index, true);
}

void Table::handlePlotDesignationChange(const AbstractColumn *col)
{
    int index = columnIndex(static_cast<const Column *>(col));
    if (index != -1)
        d_table_private.updateHorizontalHeader(index, columnCount() - 1);
}

void Table::handleDataChange(const AbstractColumn *col)
{
    int index = columnIndex(static_cast<const Column *>(col));
    if (index != -1) {
        if (col->rowCount() > rowCount()) {
            if (!::Table::isUndoRedoReplaying())
                setRowCount(col->rowCount());
        }
        // All rows: the column may have become shorter or empty (Clear Columns, Undo of the first
        // data), and the plots and the dependent formula columns have to follow that as well.
        const int lastRow = rowCount() - 1;
        if (lastRow >= 0)
            emit dataChanged(0, index, lastRow, index);
    }
}

void Table::handleMaskingChange(const AbstractColumn *col)
{
    // Masked rows are left out of plots, fits and statistics, but formulas read the cell values
    // whether or not a row is masked: dependent formula columns keep their values. Marking the
    // change lets the owning ::Table skip its dependent-column recalculation, which otherwise
    // ran once per masked row (setMasked() of one row at a time inside a macro).
    ++d_masking_change_depth;
    handleDataChange(col);
    --d_masking_change_depth;
}

void Table::handleRowsAboutToBeInserted(const AbstractColumn *col, int before, int count)
{
    int new_size = col->rowCount() + count;
    if (before <= col->rowCount() && new_size > rowCount()) {
        if (!::Table::isUndoRedoReplaying())
            setRowCount(new_size);
    }
}

void Table::handleRowsInserted(const AbstractColumn *col, int before, int count)
{
    if (d_mixed_shift_suppress_depth == 0 && !::Table::isUndoRedoReplaying()) {
        shiftMixedCellTextsOnRowsInserted(
                const_cast<Column *>(static_cast<const Column *>(col)), before, count);
    }
    int index = columnIndex(static_cast<const Column *>(col));
    if (index != -1 && before <= col->rowCount()) {
        const int lastRow = qMin(rowCount(), col->rowCount()) - 1;
        if (lastRow >= before)
            emit dataChanged(before, index, lastRow, index);
    }
}

void Table::handleRowsAboutToBeRemoved(const AbstractColumn *col, int first, int count)
{
    Q_UNUSED(col);
    Q_UNUSED(first);
    Q_UNUSED(count);
}

void Table::handleRowsRemoved(const AbstractColumn *col, int first, int count)
{
    if (d_mixed_shift_suppress_depth == 0 && !::Table::isUndoRedoReplaying()) {
        shiftMixedCellTextsOnRowsRemoved(
                const_cast<Column *>(static_cast<const Column *>(col)), first, count);
    }
    int index = columnIndex(static_cast<const Column *>(col));
    if (index != -1)
        emit dataChanged(first, index, col->rowCount() - 1, index);
}

QVariantMap Table::mixedCellTextsMap(const Column *col)
{
    if (!col)
        return QVariantMap();
    return col->property("_tg_mixed_texts").toMap();
}

QString Table::mixedCellText(const Column *col, int row)
{
    if (!col || row < 0)
        return QString();
    const QVariantMap m = col->property("_tg_mixed_texts").toMap();
    return m.value(QString::number(row)).toString();
}

bool Table::hasMixedCellText(const Column *col, int row)
{
    if (!col || row < 0)
        return false;
    const QVariantMap m = col->property("_tg_mixed_texts").toMap();
    return m.contains(QString::number(row));
}

void Table::setMixedCellText(Column *col, int row, const QString &text)
{
    if (!col || row < 0)
        return;
    QVariantMap m = col->property("_tg_mixed_texts").toMap();
    const QString key = QString::number(row);
    if (text.isEmpty())
        m.remove(key);
    else
        m.insert(key, text);
    col->setProperty("_tg_mixed_texts", m.isEmpty() ? QVariant() : QVariant(m));
}

void Table::clearMixedCellTexts(Column *col)
{
    if (col)
        col->setProperty("_tg_mixed_texts", QVariant());
}

namespace {
class TableMixedCellTextCmd : public QUndoCommand
{
public:
    TableMixedCellTextCmd(future::Table *table, Column *col, int row, const QString &oldText,
                          const QString &newText)
        : QUndoCommand(QObject::tr("Change cell text")),
          d_table(table),
          d_col(col),
          d_row(row),
          d_old(oldText),
          d_new(newText)
    {
    }

    void redo() override { apply(d_new); }
    void undo() override { apply(d_old); }

private:
    void apply(const QString &val)
    {
        if (!d_col)
            return;
        future::Table::setMixedCellText(d_col, d_row, val);
        if (d_table) {
            const int ci = d_table->columnIndex(d_col);
            if (ci >= 0)
                d_table->notifyMixedCellDataChanged(d_row, ci);
        }
    }

    QPointer<future::Table> d_table;
    QPointer<Column> d_col;
    int d_row;
    QString d_old;
    QString d_new;
};

class TableClearMixedTextsCmd : public QUndoCommand
{
public:
    TableClearMixedTextsCmd(future::Table *table, Column *col, const QVariantMap &saved)
        : QUndoCommand(QObject::tr("Clear mixed cell text")),
          d_table(table),
          d_col(col),
          d_saved(saved)
    {
    }

    void redo() override
    {
        if (!d_col)
            return;
        future::Table::clearMixedCellTexts(d_col);
        notifySavedRows();
    }

    void undo() override
    {
        if (!d_col)
            return;
        d_col->setProperty("_tg_mixed_texts", d_saved.isEmpty() ? QVariant() : QVariant(d_saved));
        notifySavedRows();
    }

private:
    void notifySavedRows()
    {
        if (!d_table || !d_col)
            return;
        const int ci = d_table->columnIndex(d_col);
        if (ci < 0)
            return;
        for (auto it = d_saved.constBegin(); it != d_saved.constEnd(); ++it) {
            bool ok = false;
            const int r = it.key().toInt(&ok);
            if (ok && r >= 0)
                d_table->notifyMixedCellDataChanged(r, ci);
        }
    }

    QPointer<future::Table> d_table;
    QPointer<Column> d_col;
    QVariantMap d_saved;
};
} // namespace

void Table::setMixedCellTextWithUndo(Column *col, int row, const QString &text)
{
    if (!col || row < 0)
        return;
    const QString oldText = mixedCellText(col, row);
    if (oldText == text)
        return;
    if (undoStack()) {
        exec(new TableMixedCellTextCmd(this, col, row, oldText, text));
    } else {
        setMixedCellText(col, row, text);
        const int ci = columnIndex(col);
        if (ci >= 0)
            notifyMixedCellDataChanged(row, ci);
    }
}

void Table::clearMixedCellTextsWithUndo(Column *col)
{
    if (!col)
        return;
    const QVariantMap saved = mixedCellTextsMap(col);
    if (saved.isEmpty())
        return;
    if (undoStack()) {
        exec(new TableClearMixedTextsCmd(this, col, saved));
    } else {
        clearMixedCellTexts(col);
        const int ci = columnIndex(col);
        if (ci >= 0) {
            for (auto it = saved.constBegin(); it != saved.constEnd(); ++it) {
                bool ok = false;
                const int r = it.key().toInt(&ok);
                if (ok && r >= 0)
                    notifyMixedCellDataChanged(r, ci);
            }
        }
    }
}

void Table::setMixedCellTextsMapWithUndo(Column *col, const QVariantMap &next)
{
    if (!col)
        return;
    pushMixedTextsMapChange(this, col, mixedCellTextsMap(col), next);
}

void Table::dropMixedCellTextsOfValidRows(Column *col, int firstRow, int lastRow)
{
    if (!col)
        return;
    const QVariantMap oldMap = mixedCellTextsMap(col);
    if (oldMap.isEmpty())
        return;
    QVariantMap next = oldMap;
    const int rows = col->rowCount();
    for (auto it = oldMap.constBegin(); it != oldMap.constEnd(); ++it) {
        bool ok = false;
        const int r = it.key().toInt(&ok);
        if (!ok || r < firstRow || (lastRow >= 0 && r > lastRow))
            continue;
        if (r < rows && !col->isInvalid(r))
            next.remove(it.key());
    }
    if (next != oldMap)
        pushMixedTextsMapChange(this, col, oldMap, next);
}

void Table::dropMixedCellTextsInRows(Column *col, int firstRow, int lastRow)
{
    if (!col || lastRow < firstRow)
        return;
    const QVariantMap oldMap = mixedCellTextsMap(col);
    if (oldMap.isEmpty())
        return;
    QVariantMap next = oldMap;
    for (auto it = oldMap.constBegin(); it != oldMap.constEnd(); ++it) {
        bool ok = false;
        const int r = it.key().toInt(&ok);
        if (ok && r >= firstRow && r <= lastRow)
            next.remove(it.key());
    }
    if (next != oldMap)
        pushMixedTextsMapChange(this, col, oldMap, next);
}

QMap<int, QString> Table::textsWithValue(const Column *col)
{
    QMap<int, QString> texts;
    if (!col || col->columnMode() != SciDAVis::ColumnMode::Text)
        return texts;
    const int rows = col->rowCount();
    for (int r = 0; r < rows; ++r) {
        if (col->isInvalid(r))
            continue;
        const QString raw = col->textAt(r);
        const QString trimmed = raw.trimmed();
        if (!trimmed.isEmpty() && !AsciiTableImportFilter::isMissingDataToken(trimmed))
            texts.insert(r, raw);
    }
    return texts;
}

QMap<int, QString> Table::unreadTexts(const Column *col, const QMap<int, QString> &texts)
{
    QMap<int, QString> unread;
    for (auto it = texts.constBegin(); it != texts.constEnd(); ++it) {
        if (col->isInvalid(it.key()))
            unread.insert(it.key(), it.value());
    }
    return unread;
}

void Table::changeColumnModeKeepingMixed(Column *col, SciDAVis::ColumnMode mode,
                                         AbstractFilter *conversionFilter)
{
    if (!col)
        return;
    if (mode == SciDAVis::ColumnMode::Text && col->columnMode() != SciDAVis::ColumnMode::Text) {
        convertColumnToTextKeepingMixed(col);
        return;
    }
    if (mode == col->columnMode()) {
        col->setColumnMode(mode, conversionFilter);
        return;
    }
    Table *owner = nullptr;
    if (AbstractAspect *p = col->parentAspect())
        owner = qobject_cast<Table *>(p);
    if (mode == SciDAVis::ColumnMode::Numeric) {
        if (col->columnMode() == SciDAVis::ColumnMode::Text) {
            const QMap<int, QString> candidates = textsWithValue(col);
            if (candidates.isEmpty()) {
                col->setColumnMode(mode, conversionFilter);
                return;
            }
            col->beginMacro(QObject::tr("%1: change column type").arg(col->name()));
            col->setColumnMode(mode, conversionFilter);
            QVariantMap nextMixed = mixedCellTextsMap(col);
            for (auto it = candidates.constBegin(); it != candidates.constEnd(); ++it) {
                const int r = it.key();
                if (r >= 0 && col->isInvalid(r))
                    nextMixed.insert(QString::number(r), it.value());
            }
            if (nextMixed != mixedCellTextsMap(col)) {
                if (owner)
                    owner->setMixedCellTextsMapWithUndo(col, nextMixed);
                else
                    col->setProperty("_tg_mixed_texts",
                                     nextMixed.isEmpty() ? QVariant() : QVariant(nextMixed));
            }
            col->endMacro();
            return;
        }
        col->setColumnMode(mode, conversionFilter);
        return;
    }
    if (mixedCellTextsMap(col).isEmpty()) {
        col->setColumnMode(mode, conversionFilter);
        return;
    }
    col->beginMacro(QObject::tr("%1: change column type").arg(col->name()));
    if (owner)
        owner->clearMixedCellTextsWithUndo(col);
    else
        clearMixedCellTexts(col);
    col->setColumnMode(mode, conversionFilter);
    col->endMacro();
}

void Table::convertColumnToTextKeepingMixed(Column *col, bool exactNumbers)
{
    if (!col || col->columnMode() == SciDAVis::ColumnMode::Text)
        return;
    Table *owner = nullptr;
    if (AbstractAspect *p = col->parentAspect())
        owner = qobject_cast<Table *>(p);
    const bool numeric = (col->columnMode() == SciDAVis::ColumnMode::Numeric);
    const QVariantMap saved = mixedCellTextsMap(col);
    // Only an empty cell shows the text left in it; a row that holds a value now (a formula,
    // Set Column Values or a number typed over the text) keeps that value.
    QMap<int, QString> keep;
    if (numeric) {
        for (auto it = saved.constBegin(); it != saved.constEnd(); ++it) {
            bool ok = false;
            const int r = it.key().toInt(&ok);
            const QString txt = it.value().toString();
            if (!ok || r < 0 || txt.isEmpty())
                continue;
            if (r >= col->rowCount() || col->isInvalid(r))
                keep.insert(r, txt);
        }
    }

    col->beginMacro(QObject::tr("%1: change column type").arg(col->name()));
    // Cleared with Undo before the type changes: handleModeChange() would otherwise drop the
    // texts without Undo, and Ctrl+Z would bring back the numeric column with empty cells.
    if (!saved.isEmpty()) {
        if (owner)
            owner->clearMixedCellTextsWithUndo(col);
        else
            clearMixedCellTexts(col);
    }
    if (numeric && exactNumbers) {
        const int rows = col->rowCount();
        QStringList texts;
        texts.reserve(rows);
        QList<Interval<int>> invalid;
        for (int r = 0; r < rows; ++r) {
            if (col->isInvalid(r)) {
                texts << QString();
                if (!invalid.isEmpty() && invalid.last().end() == r - 1)
                    invalid.last().setEnd(r);
                else
                    invalid << Interval<int>(r, r);
            } else {
                texts << QString::number(col->valueAt(r), 'g', QLocale::FloatingPointShortest);
            }
        }
        col->setColumnMode(SciDAVis::ColumnMode::Text);
        if (rows > 0) {
            col->replaceTexts(0, texts);
            col->setInvalid(invalid);
        }
    } else {
        col->setColumnMode(SciDAVis::ColumnMode::Text);
    }
    for (auto it = keep.constBegin(); it != keep.constEnd(); ++it) {
        col->setTextAt(it.key(), it.value());
        col->setInvalid(it.key(), false);
    }
    col->endMacro();
}

void Table::shiftMixedCellTextsOnRowsInserted(Column *col, int before, int count)
{
    if (!col || count <= 0)
        return;
    const QVariantMap oldMap = col->property("_tg_mixed_texts").toMap();
    if (oldMap.isEmpty())
        return;
    QVariantMap nextMap;
    for (auto it = oldMap.constBegin(); it != oldMap.constEnd(); ++it) {
        bool ok = false;
        const int r = it.key().toInt(&ok);
        if (!ok)
            continue;
        const int nr = (r >= before) ? (r + count) : r;
        nextMap.insert(QString::number(nr), it.value());
    }
    col->setProperty("_tg_mixed_texts", nextMap.isEmpty() ? QVariant() : QVariant(nextMap));
}

void Table::shiftMixedCellTextsOnRowsRemoved(Column *col, int first, int count)
{
    if (!col || first < 0 || count <= 0)
        return;
    const QVariantMap oldMap = col->property("_tg_mixed_texts").toMap();
    if (oldMap.isEmpty())
        return;
    QVariantMap nextMap;
    const qint64 last = static_cast<qint64>(first) + static_cast<qint64>(count) - 1;
    for (auto it = oldMap.constBegin(); it != oldMap.constEnd(); ++it) {
        bool ok = false;
        const int r = it.key().toInt(&ok);
        if (!ok || (r >= first && static_cast<qint64>(r) <= last))
            continue;
        const int nr = (static_cast<qint64>(r) > last) ? (r - count) : r;
        nextMap.insert(QString::number(nr), it.value());
    }
    col->setProperty("_tg_mixed_texts", nextMap.isEmpty() ? QVariant() : QVariant(nextMap));
}

void Table::notifyMixedCellDataChanged(int row, int col)
{
    if (row >= 0 && col >= 0)
        emit dataChanged(row, col, row, col);
}

// Unique connections: connecting a column twice (TableMoveColumnCmd and
// TableReconnectColumnCmd on Undo of a move) must not deliver its signals twice.
void Table::connectColumn(const Column *col)
{
    connect(col, SIGNAL(aspectDescriptionChanged(const AbstractAspect *)), this,
            SLOT(handleDescriptionChange(const AbstractAspect *)), Qt::UniqueConnection);
    connect(col, SIGNAL(plotDesignationChanged(const AbstractColumn *)), this,
            SLOT(handlePlotDesignationChange(const AbstractColumn *)), Qt::UniqueConnection);
    connect(col, SIGNAL(modeChanged(const AbstractColumn *)), this,
            SLOT(handleDataChange(const AbstractColumn *)), Qt::UniqueConnection);
    connect(col, SIGNAL(dataChanged(const AbstractColumn *)), this,
            SLOT(handleDataChange(const AbstractColumn *)), Qt::UniqueConnection);
    connect(col, SIGNAL(modeChanged(const AbstractColumn *)), this,
            SLOT(handleModeChange(const AbstractColumn *)), Qt::UniqueConnection);
    connect(col, SIGNAL(rowsAboutToBeInserted(const AbstractColumn *, int, int)), this,
            SLOT(handleRowsAboutToBeInserted(const AbstractColumn *, int, int)),
            Qt::UniqueConnection);
    connect(col, SIGNAL(rowsInserted(const AbstractColumn *, int, int)), this,
            SLOT(handleRowsInserted(const AbstractColumn *, int, int)), Qt::UniqueConnection);
    connect(col, SIGNAL(rowsAboutToBeRemoved(const AbstractColumn *, int, int)), this,
            SLOT(handleRowsAboutToBeRemoved(const AbstractColumn *, int, int)),
            Qt::UniqueConnection);
    connect(col, SIGNAL(rowsRemoved(const AbstractColumn *, int, int)), this,
            SLOT(handleRowsRemoved(const AbstractColumn *, int, int)), Qt::UniqueConnection);
    connect(col, SIGNAL(maskingChanged(const AbstractColumn *)), this,
            SLOT(handleMaskingChange(const AbstractColumn *)), Qt::UniqueConnection);
}

void Table::disconnectColumn(const Column *col)
{
    disconnect(col, 0, this, 0);
}

QVariant Table::headerData(int section, Qt::Orientation orientation, int role) const
{
    return d_table_private.headerData(section, orientation, role);
}

void Table::completeAspectInsertion(AbstractAspect *aspect, int index)
{
    Column *column = qobject_cast<Column *>(aspect);
    if (!column)
        return;
    QList<Column *> cols;
    cols.append(column);
    exec(new TableInsertColumnsCmd(d_table_private, index, cols));
}

void Table::prepareAspectRemoval(AbstractAspect *aspect)
{
    Column *column = qobject_cast<Column *>(aspect);
    if (!column)
        return;
    int first = columnIndex(column);
    QList<Column *> cols;
    cols.append(column);
    exec(new TableRemoveColumnsCmd(d_table_private, first, 1, cols));
}

void Table::setAutoRecalcFormulas(bool on)
{
    if (d_auto_recalc_formulas == on)
        return;
    d_auto_recalc_formulas = on;
    emit autoRecalcFormulasChanged(on);
}

void Table::setImportSource(const QString &path, const QString &sheet, const QString &separator,
                            const QString &encoding, int ignoredLines, int unitsRow,
                            int importColumnCount, const QString &numericLocaleName, int options)
{
    d_import_options = options;
    d_import_numeric_locale = numericLocaleName;
    d_import_source_path = path;
    d_import_source_sheet = sheet;
    d_import_source_separator = separator;
    d_import_source_encoding = encoding;
    d_import_ignored_lines = ignoredLines;
    d_import_units_row = unitsRow;
    d_import_column_count = importColumnCount;
    if (action_reimport_source)
        action_reimport_source->setEnabled(!d_import_source_path.isEmpty());
    if (ApplicationWindow *app =
                d_view ? qobject_cast<ApplicationWindow *>(d_view->window()) : nullptr)
        app->updateReimportAction();
}

void Table::save(QXmlStreamWriter *writer) const
{
    int cols = columnCount();
    int rows = rowCount();
    writer->writeStartElement("table");
    writeBasicAttributes(writer);
    writer->writeAttribute("columns", QString::number(cols));
    writer->writeAttribute("rows", QString::number(rows));
    writer->writeAttribute("auto_recalc_formulas", QString::number(d_auto_recalc_formulas ? 1 : 0));
    if (d_origin_formulas_pending)
        writer->writeAttribute("origin_formulas_pending", QStringLiteral("1"));
    writer->writeAttribute("formula_log_base", "10");
    const QString sheetLabel = property("_tg_sheet_label").toString();
    if (!sheetLabel.isEmpty())
        writer->writeAttribute("sheet_label", sheetLabel);
    if (property("_tg_result_sheet").toBool())
        writer->writeAttribute("result_sheet", QStringLiteral("1"));
    if (!d_import_source_path.isEmpty()) {
        writer->writeAttribute("import_source_path", d_import_source_path);
        if (!d_import_source_sheet.isEmpty())
            writer->writeAttribute("import_source_sheet", d_import_source_sheet);
        if (!d_import_source_separator.isEmpty())
            writer->writeAttribute("import_source_separator", d_import_source_separator);
        if (!d_import_source_encoding.isEmpty())
            writer->writeAttribute("import_source_encoding", d_import_source_encoding);
        if (d_import_ignored_lines != 0)
            writer->writeAttribute("import_source_ignored",
                                   QString::number(d_import_ignored_lines));
        if (d_import_units_row >= 0)
            writer->writeAttribute("import_source_units", QString::number(d_import_units_row));
        if (d_import_column_count >= 0)
            writer->writeAttribute("import_source_columns",
                                   QString::number(d_import_column_count));
        if (!d_import_numeric_locale.isEmpty())
            writer->writeAttribute("import_source_numeric_locale", d_import_numeric_locale);
        if (d_import_options != 0)
            writer->writeAttribute("import_source_options", QString::number(d_import_options));
    }
    writeCommentElement(writer);

    for (int col = 0; col < cols; col++)
        column(col)->save(writer);
    for (int col = 0; col < cols; col++) {
        writer->writeStartElement("column_width");
        writer->writeAttribute("column", QString::number(col));
        writer->writeCharacters(QString::number(columnWidth(col)));
        writer->writeEndElement();
    }
    for (int col = 0; col < cols; col++) {
        const QVariantMap mixed = mixedCellTextsMap(column(col));
        if (mixed.isEmpty())
            continue;
        QList<int> rowsList;
        rowsList.reserve(mixed.size());
        for (auto it = mixed.constBegin(); it != mixed.constEnd(); ++it) {
            bool ok = false;
            const int r = it.key().toInt(&ok);
            if (ok && r >= 0 && !it.value().toString().isEmpty())
                rowsList.append(r);
        }
        std::sort(rowsList.begin(), rowsList.end());
        for (int r : rowsList) {
            writer->writeStartElement("mixed_text");
            writer->writeAttribute("column", QString::number(col));
            writer->writeAttribute("row", QString::number(r));
            writer->writeCharacters(mixed.value(QString::number(r)).toString());
            writer->writeEndElement();
        }
    }
    writer->writeEndElement(); // "table"
}

bool Table::load(XmlStreamReader *reader)
{
    if (reader->isStartElement() && reader->name() == "table") {
        setColumnCount(0);
        setRowCount(0);
        setComment("");

        if (!readBasicAttributes(reader))
            return false;

        const QString arAttr = reader->attributes().value("auto_recalc_formulas").toString();
        const bool loadedAutoRecalc = arAttr.isEmpty() ? true : (arAttr.toInt() != 0);
        d_origin_formulas_pending =
                reader->attributes().value("origin_formulas_pending").toString().toInt() != 0;
        const bool migrateLegacyLog =
                (reader->attributes().value("formula_log_base") != QLatin1String("10")
                 && property("_tg_formula_log_base").toString() != QLatin1String("10"));
        d_auto_recalc_formulas = false;
        emit autoRecalcFormulasChanged(false);

        const QXmlStreamAttributes attrs = reader->attributes();
        const QString loadedSheetLabel = attrs.value("sheet_label").toString();
        setProperty("_tg_sheet_label",
                    loadedSheetLabel.isEmpty() ? QVariant() : QVariant(loadedSheetLabel));
        setProperty("_tg_result_sheet",
                    attrs.value("result_sheet").toInt() != 0 ? QVariant(true) : QVariant());
        const int loadedIgnored = attrs.hasAttribute("import_source_ignored")
                ? attrs.value("import_source_ignored").toInt()
                : 0;
        const int loadedUnits = attrs.hasAttribute("import_source_units")
                ? attrs.value("import_source_units").toInt()
                : -1;
        const int loadedCols = attrs.hasAttribute("import_source_columns")
                ? attrs.value("import_source_columns").toInt()
                : -1;
        setImportSource(attrs.value("import_source_path").toString(),
                        attrs.value("import_source_sheet").toString(),
                        attrs.value("import_source_separator").toString(),
                        attrs.value("import_source_encoding").toString(), loadedIgnored,
                        loadedUnits, loadedCols,
                        attrs.value("import_source_numeric_locale").toString(),
                        attrs.value("import_source_options").toInt());

        // read dimensions
        bool ok1, ok2;
        int rows, cols;
        rows = reader->readAttributeInt("rows", &ok1);
        cols = reader->readAttributeInt("columns", &ok2);
        if (!ok1 || !ok2) {
            reader->raiseError(tr("invalid row or column count"));
            return false;
        }
        // Enforce both per-axis bounds and a 25M-cell product cap (matching OPJ/OPJU/Matrix
        // loaders) so crafted XML cannot allocate unbounded headers or column buffers.
        if (rows < 0 || cols < 0 || !fitsProjectFile(rows, cols)) {
            reader->raiseError(tr("row or column count out of range"));
            return false;
        }

        setRowCount(rows);
        // The columns are added in one appendColumns() call: adding them one by one ran the
        // whole column-insertion machinery (undo macro, header update, view geometry) once per
        // column and made opening a project with a 2000-column table take ~18 s (16 s of it in
        // appendColumns). Elements that refer to the columns read so far (column_width) and the
        // end of the table flush the pending columns first.
        QList<Column *> pendingColumns;
        auto flushColumns = [&]() {
            if (!pendingColumns.isEmpty())
                appendColumns(pendingColumns);
            pendingColumns.clear();
        };
        auto cleanupOnLoadFailure = [&]() {
            qDeleteAll(pendingColumns);
            pendingColumns.clear();
            setColumnCount(0);
            setRowCount(0);
        };
        // read child elements
        while (!reader->atEnd()) {
            reader->readNext();

            if (reader->isEndElement())
                break;

            if (reader->isStartElement()) {
                if (reader->name() != "column")
                    flushColumns();
                if (reader->name() == "comment") {
                    if (!readCommentElement(reader)) {
                        cleanupOnLoadFailure();
                        return false;
                    }
                } else if (reader->name() == "column") {
                    const int nextCols = columnCount() + pendingColumns.size() + 1;
                    if (nextCols > cols || !fitsProjectFile(rows, nextCols)) {
                        cleanupOnLoadFailure();
                        reader->raiseError(tr("row or column count out of range"));
                        return false;
                    }
                    Column *column = new Column(tr("Column %1").arg(1), SciDAVis::ColumnMode::Text);
                    // Version 1.1.0 could write a formula column with the rows it had before rows
                    // of the table were removed. The surplus rows go, but the table grows if
                    // there is anything in them that was not calculated.
                    column->setProperty("_tg_load_max_rows", 25000000 / qMax(1, cols));
                    if (!column->load(reader)) {
                        delete column;
                        cleanupOnLoadFailure();
                        return false;
                    }
                    column->setProperty("_tg_load_max_rows", QVariant());
                    int used = column->rowCount();
                    while (used > rows
                           && (column->isInvalid(used - 1) || !column->formula(used - 1).isEmpty()))
                        --used;
                    if (used >= rows && used < column->rowCount())
                        column->removeRows(used, column->rowCount() - used);
                    rows = qMax(rows, used);
                    if (!fitsProjectFile(rows, nextCols)) {
                        delete column;
                        cleanupOnLoadFailure();
                        reader->raiseError(tr("row index out of range"));
                        return false;
                    }
                    pendingColumns.append(column);
                } else if (reader->name() == "column_width") {
                    if (!readColumnWidthElement(reader)) {
                        cleanupOnLoadFailure();
                        return false;
                    }
                } else if (reader->name() == "mixed_text") {
                    bool okCol = false;
                    bool okRow = false;
                    const int mCol = reader->readAttributeInt("column", &okCol);
                    const int mRow = reader->readAttributeInt("row", &okRow);
                    const QString mText = reader->readElementText();
                    if (okCol && okRow && mCol >= 0 && mCol < columnCount() && mRow >= 0
                        && mRow < rowCount() && !mText.isEmpty()) {
                        setMixedCellText(column(mCol), mRow, mText);
                    }
                } else // unknown element
                {
                    reader->raiseWarning(tr("unknown element '%1'").arg(reader->name().toString()));
                    if (!reader->skipToEndElement()) {
                        cleanupOnLoadFailure();
                        return false;
                    }
                }
            }
        }
        flushColumns();
        if (cols != columnCount())
            reader->raiseWarning(tr("columns attribute and number of read columns do not match"));

        if (migrateLegacyLog) {
            for (int c = 0; c < columnCount(); ++c) {
                Column *colObj = column(c);
                if (!colObj)
                    continue;
                for (const Interval<int> &iv : colObj->formulaIntervals()) {
                    const QString oldF = colObj->formula(iv.start());
                    const QString newF = migrateLegacyFormula(oldF);
                    if (newF != oldF)
                        colObj->setFormula(iv, newF);
                }
            }
        }

        d_auto_recalc_formulas = loadedAutoRecalc;
        emit autoRecalcFormulasChanged(loadedAutoRecalc);
    } else // no table element
        reader->raiseError(tr("no table element found"));

    return !reader->hasError();
}

void Table::adjustActionNames()
{
    if (!d_view)
        return;

    QString action_name;
    if (d_view->areCommentsShown())
        action_name = tr("Hide Comments");
    else
        action_name = tr("Show Comments");
    action_toggle_comments->setText(action_name);

    if (d_view->isControlTabBarVisible())
        action_name = tr("Hide Controls");
    else
        action_name = tr("Show Controls");
    action_toggle_tabbar->setText(action_name);
}

bool Table::readColumnWidthElement(XmlStreamReader *reader)
{
    Q_ASSERT(reader->isStartElement() && reader->name() == "column_width");
    bool ok;
    int col = reader->readAttributeInt("column", &ok);
    if (!ok || col < 0 || col >= columnCount()) {
        reader->raiseError(tr("invalid or missing column index"));
        return false;
    }
    QString str = reader->readElementText();
    int value = str.toInt(&ok);
    if (!ok) {
        reader->raiseError(tr("invalid column width"));
        return false;
    }
    if (d_view)
        d_view->setColumnWidth(col, value);
    else
        setColumnWidth(col, value);
    return true;
}

void Table::setColumnWidth(int col, int width)
{
    d_table_private.setColumnWidth(col, width);
}

int Table::columnWidth(int col) const
{
    return d_table_private.columnWidth(col);
}

/* ========================= static methods ======================= */
ActionManager *Table::action_manager = 0;

ActionManager *Table::actionManager()
{
    if (!action_manager)
        initActionManager();

    return action_manager;
}

void Table::initActionManager()
{
    if (!action_manager)
        action_manager = new ActionManager();

    action_manager->setTitle(tr("Table"));
    volatile Table *action_creator = new Table(); // initialize the action texts
    delete action_creator;
}

/* ========================== Table::Private ====================== */

Column *Table::Private::column(int index) const
{
    return d_columns.value(index);
}

Column *Table::Private::currentColumn() const
{
    if ((-1 < d_current_column) && (d_current_column < d_columns.size()))
        return d_columns.value(d_current_column);
    return nullptr;
}

bool future::Table::Private::setCurrentColumn(int index)
{
    if ((-1 < index) && (index < d_columns.size())) {
        d_current_column = index;
        return true;
    }
    d_current_column = -1;
    return false;
}

void Table::Private::replaceColumns(int first, QList<Column *> new_cols)
{
    if ((first < 0) || (first + new_cols.size() > d_column_count))
        return;

    int count = new_cols.size();
    emit d_owner.columnsAboutToBeReplaced(first, new_cols.count());
    for (int i = 0; i < count; i++) {
        int rows = new_cols.at(i)->rowCount();
        if (rows > d_row_count)
            setRowCount(rows);

        if (d_columns.at(first + i))
            d_columns.at(first + i)->notifyReplacement(new_cols.at(i));

        d_columns[first + i] = new_cols.at(i);
        d_owner.connectColumn(new_cols.at(i));
    }
    Column::touchFormulaEpoch(); // the formula columns of this table may have changed
    updateHorizontalHeader(first, first + count - 1);
    emit d_owner.columnsReplaced(first, new_cols.count());
    emit d_owner.dataChanged(0, first, d_row_count - 1, first + count - 1);
}

void Table::Private::insertColumns(int before, QList<Column *> cols)
{
    int count = cols.count();

    if ((count < 1) || (before > d_column_count))
        return;

    Q_ASSERT(before >= 0);

    int i, rows;
    for (i = 0; i < count; i++) {
        rows = cols.at(i)->rowCount();
        if (rows > d_row_count)
            setRowCount(rows);
    }

    emit d_owner.columnsAboutToBeInserted(before, cols);
    for (int i = count - 1; i >= 0; i--) {
        d_columns.insert(before, cols.at(i));
        d_owner.connectColumn(cols.at(i));
        d_column_widths.insert(before, Table::defaultColumnWidth());
    }
    d_column_count += count;
    Column::touchFormulaEpoch(); // the formula columns of this table may have changed
    emit d_owner.columnsInserted(before, cols.count());
    updateHorizontalHeader(before, before + count - 1);
}

void Table::Private::removeColumns(int first, int count)
{
    if ((count < 1) || (first >= d_column_count))
        return;

    Q_ASSERT(first >= 0);

    Q_ASSERT(first + count <= d_column_count);

    emit d_owner.columnsAboutToBeRemoved(first, count);
    for (int i = count - 1; i >= 0; i--) {
        d_owner.disconnectColumn(d_columns.at(first));
        d_columns.removeAt(first);
        d_column_widths.removeAt(first);
    }
    d_column_count -= count;
    Column::touchFormulaEpoch(); // the formula columns of this table may have changed
    emit d_owner.columnsRemoved(first, count);
    updateHorizontalHeader(first, d_column_count - 1);
}

void Table::Private::restoreColumnWidth(int col, int width)
{
    setColumnWidth(col, width);
    if (d_owner.d_view)
        d_owner.d_view->showColumnWidth(col, width);
}

void Table::Private::appendColumns(QList<Column *> cols)
{
    insertColumns(d_column_count, cols);
}

void Table::Private::moveColumn(int from, int to)
{
    if (from < 0 || from >= d_column_count)
        return;
    if (to < 0 || to >= d_column_count)
        return;

    d_columns.move(from, to);
    Column::touchFormulaEpoch(); // formula column indices changed
    d_owner.connectColumn(d_columns.at(to));
    d_column_widths.move(from, to);
    updateHorizontalHeader(qMin(from, to), qMax(from, to));
    emit d_owner.dataChanged(0, from, d_row_count - 1, from);
    emit d_owner.dataChanged(0, to, d_row_count - 1, to);
    if (d_owner.d_view)
        d_owner.d_view->rereadSectionSizes();
}

void Table::Private::reconnectColumn(int index)
{
    if (index >= 0 && index < d_column_count)
        d_owner.connectColumn(d_columns.at(index));
}

void Table::Private::setRowCount(int rows)
{
    int diff = rows - d_row_count;
    int old_row_count = d_row_count;
    if (diff == 0)
        return;

    if (diff > 0) {
        emit d_owner.rowsAboutToBeInserted(d_row_count, diff);
        d_row_count = rows;
        updateVerticalHeader(d_row_count - diff);
        emit d_owner.rowsInserted(old_row_count, diff);
    } else {
        emit d_owner.rowsAboutToBeRemoved(rows, -diff);
        d_row_count = rows;
        emit d_owner.rowsRemoved(rows, -diff);
    }
}

QString Table::Private::columnHeader(int col)
{
    return headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
}

int Table::Private::numColsWithPD(SciDAVis::PlotDesignation pd)
{
    int count = 0;

    for (int i = 0; i < d_column_count; i++)
        if (d_columns.at(i)->plotDesignation() == pd)
            count++;

    return count;
}

void Table::Private::updateVerticalHeader(int start_row)
{
    int current_size = d_vertical_header_data.size(), i;
    for (i = start_row; i < current_size; i++)
        d_vertical_header_data.replace(i, i + 1);
    for (; i < d_row_count; i++)
        d_vertical_header_data << i + 1;
    emit d_owner.headerDataChanged(Qt::Vertical, start_row, d_row_count - 1);
}

void Table::Private::updateHorizontalHeader(int start_col, int end_col, bool only_range)
{
    // A name or type change (only_range) leaves the designations, and so the numbering mode,
    // as they are. Every other change (a designation, the insertion, removal, replacement or
    // move of columns and their undo/redo) comes here without only_range and recounts the X
    // columns, so the cached mode is right whenever d_header_labels_valid is set.
    const bool multi_x = (only_range && d_header_labels_valid) ? d_header_multi_x
                                                               : numColsWithPD(SciDAVis::X) > 1;
    const bool mode_changed = !d_header_labels_valid || multi_x != d_header_multi_x;
    if (start_col > end_col) {
        // No column left at or after start_col (the last columns were removed), but the
        // numbering of the others may still change: "A[X1] B[Y1] C[X2]" without C is
        // "A[X] B[Y]".
        if (only_range || !mode_changed)
            return;
        if (d_column_count <= 0) {
            d_header_labels_valid = true;
            d_header_multi_x = multi_x;
            return;
        }
        start_col = 0;
        end_col = d_column_count - 1;
    }

    while (d_horizontal_header_data.size() < d_column_count)
        d_horizontal_header_data << QString();

    // The label of column i depends on its own name and designation and, with several X
    // columns, on the number of X columns up to i. Labels left of start_col therefore stay
    // valid unless the numbering mode changed; rebuilding every label on each column change
    // made adding or renaming the columns of a wide table quadratic in the column count.
    int from = 0;
    int to = d_column_count - 1;
    if (d_header_labels_valid && multi_x == d_header_multi_x) {
        from = qBound(0, start_col, d_column_count);
        if (only_range)
            to = qMin(end_col, d_column_count - 1);
    }

    int x_cols = 0;
    if (multi_x) {
        for (int i = 0; i < from; i++)
            if (d_columns.at(i)->plotDesignation() == SciDAVis::X)
                ++x_cols;
    }
    for (int i = from; i <= to; i++) {
        const Column *col = d_columns.at(i);
        const SciDAVis::PlotDesignation pd = col->plotDesignation();
        QString suffix;
        switch (pd) {
        case SciDAVis::X:
            suffix = QStringLiteral("X");
            if (multi_x)
                suffix += QString::number(++x_cols);
            break;
        case SciDAVis::Y:
            suffix = QStringLiteral("Y");
            break;
        case SciDAVis::Z:
            suffix = QStringLiteral("Z");
            break;
        case SciDAVis::xErr:
            suffix = QStringLiteral("xEr");
            break;
        case SciDAVis::yErr:
            suffix = QStringLiteral("yEr");
            break;
        default:
            break;
        }
        if (suffix.isEmpty()) {
            composeColumnHeader(i, col->name());
            continue;
        }
        if (multi_x && pd != SciDAVis::X && x_cols > 0)
            suffix += QString::number(x_cols);
        composeColumnHeader(i, col->name() + QLatin1Char('[') + suffix + QLatin1Char(']'));
    }
    if (to == d_column_count - 1) {
        d_header_labels_valid = true;
        d_header_multi_x = multi_x;
    }
    if (from < start_col) // the numbering mode changed: every label was rebuilt
        emit d_owner.headerDataChanged(Qt::Horizontal, 0, qMax(end_col, to));
    else
        emit d_owner.headerDataChanged(Qt::Horizontal, start_col, end_col);
}

void Table::Private::composeColumnHeader(int col, const QString &label)
{
    if (col >= d_horizontal_header_data.size())
        d_horizontal_header_data << label;
    else
        d_horizontal_header_data.replace(col, label);
}

QVariant Table::Private::headerData(int section, Qt::Orientation orientation, int role) const
{
    switch (orientation) {
    case Qt::Horizontal:
        if (section >= d_horizontal_header_data.size())
            return QVariant();
        // A column whose automatic formula recalculation failed (error or circular reference)
        // gets a warning icon, red text and the reason in its tooltip.
        if (section < d_columns.size() && !d_columns.at(section)->formulaError().isEmpty()) {
            switch (role) {
            case Qt::ToolTipRole:
                return d_horizontal_header_data.at(section) + QStringLiteral("\n")
                        + d_columns.at(section)->formulaError();
            case Qt::DecorationRole:
                return QApplication::style()->standardIcon(QStyle::SP_MessageBoxWarning);
            case Qt::ForegroundRole:
                return QColor(200, 0, 0);
            default:
                break;
            }
        }
        switch (role) {
        case Qt::DisplayRole:
        case Qt::ToolTipRole:
        case Qt::EditRole:
            return d_horizontal_header_data.at(section);
        case Qt::DecorationRole:
            return d_columns.at(section)->icon();
        case TableModel::CommentRole:
            return d_columns.at(section)->comment();
        }
        break;
    case Qt::Vertical:
        if (section >= d_vertical_header_data.size())
            return QVariant();
        switch (role) {
        case Qt::DisplayRole:
        case Qt::ToolTipRole:
            return d_vertical_header_data.at(section);
        }
        break;
    }
    return QVariant();
}

} // namespace
