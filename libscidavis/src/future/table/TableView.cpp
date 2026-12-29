/***************************************************************************
    File                 : TableView.cpp
    Project              : SciDAVis
    Description          : View class for Table
    --------------------------------------------------------------------
    Copyright            : (C) 2007 Tilman Benkert (thzs*gmx.net)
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
#include "table/TableView.h"
#include "table/TableModel.h"
#include "table/TableItemDelegate.h"
#include "table/tablecommands.h"
#include "table/TableDoubleHeaderView.h"

#include "core/column/Column.h"
#include "core/AbstractFilter.h"
#include "core/datatypes/SimpleCopyThroughFilter.h"
#include "core/datatypes/Double2StringFilter.h"
#include "core/datatypes/String2DoubleFilter.h"
#include "core/datatypes/DateTime2StringFilter.h"
#include "core/datatypes/String2DateTimeFilter.h"
#include "core/datatypes/Double2DateTimeFilter.h"

#include <QKeyEvent>
#include <QChildEvent>
#include <QAbstractButton>
#include <QtDebug>
#include <QHeaderView>
#include <QRect>
#include <QPoint>
#include <QSize>
#include <QFontMetrics>
#include <QFont>
#include <QItemSelectionModel>
#include <QItemSelection>
#include <QShortcut>
#include <QModelIndex>
#include <QGridLayout>
#include <QScrollArea>
#include <QMenu>
#include <QClipboard>
#include <QApplication>
#include <QDrag>
#include <QMimeData>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextCursor>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMetaObject>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QToolTip>
#include <QLocale>
#include <QMap>
#include <algorithm>
#include <cmath>
#include "ApplicationWindow.h"
#include "Fit.h"
#include "Graph.h"
#include "GraphInspectorDock.h"
#include <qwt_plot.h>
#include "I18nJapanese.h"
#include "IconLoader.h"
#include "MultiLayer.h"
#include "SafeModalDialog.h"
#include "Table.h"
#include "Workbook.h"

#include <QTimer>

namespace {

static void registerTableViewTranslations()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    auto reg = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                  QString::fromUtf8(ja));
    };
    reg("Add to Graph", "グラフへ追加");
    reg("+ Add Column", "+列追加");
    reg("Append a new Y column to this worksheet", "このワークシートの末尾に新しいY列を追加します");
    reg("Tools", "ツール");
    reg("Worksheet Tools (Find/Replace, Fill Down, Re-import)",
        "ワークシートツール (検索/置換・下方向へコピー・元ファイルから再読込)");
    reg("Find / Replace...", "検索と置換...");
    reg("Find...", "検索...");
    ToriGraphFullJapaneseTranslator::registerContextTranslation(
            QStringLiteral("TableView"), QStringLiteral("Fill Down"),
            QString::fromUtf8("下方向へコピー"));
    reg("Re-import from Source", "元ファイルから再読込");
    reg("Toggle Column Type & Format Side Panel", "列の型・書式サイドパネルを切り替え");
    reg("Enter formula for selected column(s) and press Enter to recalculate",
        "選択列の数式を入力して Enter で再計算します");
    reg("e.g. col(\"1\")*2 (Enter)", "例: col(\"1\")*2 (Enter)");
    reg("N = %1  |  Mean = %2  |  SD = %3", "N = %1  |  平均 = %2  |  SD = %3");
    reg("N = 1  |  Mean = %1  |  SD = --", "N = 1  |  平均 = %1  |  SD = --");
    reg("Col", "列");
    reg("Func", "関数");
    reg("Insert column reference col(\"...\")", "列参照 col(\"...\") を挿入");
    reg("Insert mathematical function", "数式関数を挿入");
    reg("Apply formula (Enter)", "数式を適用 (Enter)");
    reg("Discard formula edits (Esc)", "編集を取り消す (Esc)");
    reg("Add to \"%1\"", "グラフ「%1」に追加");
    reg("Add to \"%1\" (Right Y)", "グラフ「%1」に追加 (右Y軸)");
    reg("Add to New Graph", "新規グラフに追加");
    reg("New Graph", "新規グラフ");
    reg("Add to Specific Graph", "グラフを選んで追加");
    reg("Left Y", "左Y軸");
    reg("Right Y", "右Y軸");
    reg("Add selected Y column(s) to graph \"%1\"", "選択中のY列をグラフ「%1」に追加します");
    reg("Add selected Y column(s) to a new graph", "選択中のY列から新規グラフを作成します");
}

static QChar toUnicodeSubChar(QChar ch, bool *converted = nullptr)
{
    if (converted)
        *converted = true;
    switch (ch.unicode()) {
    case '0': return QChar(0x2080);
    case '1': return QChar(0x2081);
    case '2': return QChar(0x2082);
    case '3': return QChar(0x2083);
    case '4': return QChar(0x2084);
    case '5': return QChar(0x2085);
    case '6': return QChar(0x2086);
    case '7': return QChar(0x2087);
    case '8': return QChar(0x2088);
    case '9': return QChar(0x2089);
    case '+': return QChar(0x208A);
    case '-': return QChar(0x208B);
    case '=': return QChar(0x208C);
    case '(': return QChar(0x208D);
    case ')': return QChar(0x208E);
    case 'a': return QChar(0x2090);
    case 'e': return QChar(0x2091);
    case 'o': return QChar(0x2092);
    case 'x': return QChar(0x2093);
    case 'i': return QChar(0x1D62);
    case 'r': return QChar(0x1D63);
    case 'u': return QChar(0x1D64);
    case 'v': return QChar(0x1D65);
    case 'n': return QChar(0x2099);
    default:
        if (converted)
            *converted = false;
        return ch;
    }
}

static QChar toUnicodeSupChar(QChar ch, bool *converted = nullptr)
{
    if (converted)
        *converted = true;
    switch (ch.unicode()) {
    case '0': return QChar(0x2070);
    case '1': return QChar(0x00B9);
    case '2': return QChar(0x00B2);
    case '3': return QChar(0x00B3);
    case '4': return QChar(0x2074);
    case '5': return QChar(0x2075);
    case '6': return QChar(0x2076);
    case '7': return QChar(0x2077);
    case '8': return QChar(0x2078);
    case '9': return QChar(0x2079);
    case '+': return QChar(0x207A);
    case '-': return QChar(0x207B);
    case '=': return QChar(0x207C);
    case '(': return QChar(0x207D);
    case ')': return QChar(0x207E);
    case 'n': return QChar(0x207F);
    case 'i': return QChar(0x2071);
    default:
        if (converted)
            *converted = false;
        return ch;
    }
}

static QString convertPlainRunToUnicodeSubSup(const QString &src, bool isSup)
{
    QString out;
    out.reserve(src.size());
    for (QChar ch : src)
        out.append(isSup ? toUnicodeSupChar(ch) : toUnicodeSubChar(ch));
    return out;
}

static void applyUnicodeSymbolOrSubSupToEditor(QWidget *target, const QString &literalSym,
                                               int subSupMode /* 0=literal, 1=sub, 2=sup */)
{
    if (!target)
        return;
    if (QLineEdit *le = qobject_cast<QLineEdit *>(target)) {
        if (subSupMode == 1 || subSupMode == 2) {
            const bool isSup = (subSupMode == 2);
            if (le->hasSelectedText()) {
                const int start = le->selectionStart();
                const QString sel = le->selectedText();
                const QString conv = convertPlainRunToUnicodeSubSup(sel, isSup);
                le->insert(conv);
                le->setSelection(start, conv.length());
            } else {
                const QString cur = le->text();
                const int pos = le->cursorPosition();
                int runStart = pos;
                while (runStart > 0) {
                    bool ok = false;
                    const QChar prev = cur.at(runStart - 1);
                    if (isSup)
                        toUnicodeSupChar(prev, &ok);
                    else
                        toUnicodeSubChar(prev, &ok);
                    if (!ok && prev != QLatin1Char('.') && prev != QLatin1Char('/'))
                        break;
                    if ((prev == QLatin1Char('.') || prev == QLatin1Char('/'))
                        && runStart == pos)
                        break;
                    --runStart;
                }
                if (runStart < pos) {
                    const QString replaced =
                            convertPlainRunToUnicodeSubSup(cur.mid(runStart, pos - runStart), isSup);
                    le->setSelection(runStart, pos - runStart);
                    le->insert(replaced);
                } else {
                    le->insert(isSup ? QString::fromUtf8("\xC2\xB2")
                                     : QString::fromUtf8("\xE2\x82\x82"));
                }
            }
        } else {
            le->insert(literalSym);
        }
        le->setFocus();
    } else if (QTextEdit *te = qobject_cast<QTextEdit *>(target)) {
        QTextCursor tc = te->textCursor();
        if (subSupMode == 1 || subSupMode == 2) {
            const bool isSup = (subSupMode == 2);
            if (tc.hasSelection())
                tc.insertText(convertPlainRunToUnicodeSubSup(tc.selectedText(), isSup));
            else
                tc.insertText(isSup ? QString::fromUtf8("\xC2\xB2")
                                    : QString::fromUtf8("\xE2\x82\x82"));
        } else {
            tc.insertText(literalSym);
        }
        te->setFocus();
    }
}

enum WorksheetQuickRoleCode {
    QuickRoleNone = int(SciDAVis::noDesignation),
    QuickRoleX = int(SciDAVis::X),
    QuickRoleY = int(SciDAVis::Y),
    QuickRoleZ = int(SciDAVis::Z),
    QuickRoleXErr = int(SciDAVis::xErr),
    QuickRoleYErr = int(SciDAVis::yErr),
    QuickRoleLabel = 100
};

struct ScopedUiFlagGuard
{
    bool &flag;
    bool prev;
    explicit ScopedUiFlagGuard(bool &f) : flag(f), prev(f) { flag = true; }
    ~ScopedUiFlagGuard() { flag = prev; }
};

static ApplicationWindow *findOwningAppWindow(QWidget *w)
{
    for (QWidget *cur = w; cur != nullptr; cur = cur->parentWidget()) {
        if (ApplicationWindow *aw = qobject_cast<ApplicationWindow *>(cur))
            return aw;
        if (ApplicationWindow *winAw = qobject_cast<ApplicationWindow *>(cur->window()))
            return winAw;
    }
    for (QWidget *tlw : QApplication::topLevelWidgets()) {
        if (ApplicationWindow *aw = qobject_cast<ApplicationWindow *>(tlw))
            return aw;
    }
    return nullptr;
}

static void updateWorksheetQuickBarMetrics(QFrame *quickBar, QToolButton *btnX, QToolButton *btnY,
                                           QToolButton *btnYErr, QToolButton *moreBtn,
                                           QToolButton *btnLine, QToolButton *btnLp,
                                           QToolButton *btnScatter, QToolButton *btnAdd,
                                           QToolButton *btnColProps, QLabel *lblFx)
{
    if (!quickBar)
        return;

    // An icon-only button without an icon would be invisible: fall back to its text.
    auto effectiveStyle = [](QToolButton *b, Qt::ToolButtonStyle st) -> Qt::ToolButtonStyle {
        if (b && st == Qt::ToolButtonIconOnly && b->icon().isNull())
            return Qt::ToolButtonTextOnly;
        if (b && st == Qt::ToolButtonTextBesideIcon && b->icon().isNull())
            return Qt::ToolButtonTextOnly;
        return st;
    };

    QToolButton *btnTools =
            quickBar->findChild<QToolButton *>(QStringLiteral("WorksheetQuickToolsBtn"));
    auto calcBtnWidth = [&effectiveStyle, btnTools](QToolButton *b,
                                                    Qt::ToolButtonStyle st) -> int {
        if (!b)
            return 0;
        b->ensurePolished();
        st = effectiveStyle(b, st);
        const bool hasSplitMenu =
                (b->menu() && b->popupMode() == QToolButton::MenuButtonPopup);
        const int arrowW = hasSplitMenu ? 28 : ((b == btnTools && b->menu()) ? 16 : 0);
        if (st == Qt::ToolButtonIconOnly)
            return b->iconSize().width() + 14 + (hasSplitMenu ? 16 : ((b == btnTools && b->menu()) ? 12 : 0));
        QFont bf = b->font();
        bf.setBold(true);
        if (bf.pointSizeF() > 0.0 && bf.pointSizeF() < 10.8)
            bf.setPointSizeF(10.8);
        const QFontMetrics fm(bf);
        const int textW = qMax(fm.horizontalAdvance(b->text()),
                               b->fontMetrics().horizontalAdvance(b->text()));
        const int iconW = (st == Qt::ToolButtonTextBesideIcon && !b->icon().isNull())
                ? (b->iconSize().width() + 6)
                : 0;
        const int computed = textW + iconW + 24 + arrowW;
        return qMax(computed, b->sizeHint().width() + 4);
    };

    QToolButton *btnAddCol =
            quickBar->findChild<QToolButton *>(QStringLiteral("WorksheetQuickAddColumnBtn"));
    QWidget *rows[3] = { quickBar->findChild<QWidget *>(QStringLiteral("WorksheetQuickRow1")),
                         quickBar->findChild<QWidget *>(QStringLiteral("WorksheetQuickRow1Wrap")),
                         quickBar->findChild<QWidget *>(QStringLiteral("WorksheetQuickRow2Wrap")) };
    QFrame *groups[3] = { quickBar->findChild<QFrame *>(QStringLiteral("WorksheetRoleGroup")),
                          quickBar->findChild<QFrame *>(QStringLiteral("WorksheetPlotGroup")),
                          quickBar->findChild<QFrame *>(
                                  QStringLiteral("WorksheetSettingsGroup")) };

    // Candidate configurations, richest first (keep labeled styles ahead of IconOnly).
    struct Cfg
    {
        Qt::ToolButtonStyle plot;
        Qt::ToolButtonStyle settings;
        bool foldYErr;
    };
    static const Cfg cfgs[] = {
        { Qt::ToolButtonTextBesideIcon, Qt::ToolButtonTextBesideIcon, false },
        { Qt::ToolButtonTextOnly, Qt::ToolButtonTextBesideIcon, false },
        { Qt::ToolButtonTextBesideIcon, Qt::ToolButtonTextOnly, false },
        { Qt::ToolButtonTextOnly, Qt::ToolButtonTextOnly, false },
        { Qt::ToolButtonTextBesideIcon, Qt::ToolButtonIconOnly, false },
        { Qt::ToolButtonTextOnly, Qt::ToolButtonIconOnly, false },
        { Qt::ToolButtonIconOnly, Qt::ToolButtonIconOnly, false },
        { Qt::ToolButtonIconOnly, Qt::ToolButtonIconOnly, true },
    };
    const int cfgCount = int(sizeof(cfgs) / sizeof(cfgs[0]));

    const int barW = quickBar->width();
    const int availW = qMax(0, barW - 14); // 6px left + 6px right layout margin + 2px safety
    const int groupSpacing = 6;

    auto pillWidth = [](int sum, int n) -> int { return n > 0 ? sum + 2 * (n - 1) + 8 : 0; };

    auto groupWidths = [&](const Cfg &c, int gw[3]) {
        const Qt::ToolButtonStyle roleSt = Qt::ToolButtonTextOnly;
        int roleSum = calcBtnWidth(btnX, roleSt) + calcBtnWidth(btnY, roleSt)
                + calcBtnWidth(moreBtn, roleSt);
        int roleN = 3;
        if (!c.foldYErr && btnYErr) {
            roleSum += calcBtnWidth(btnYErr, roleSt);
            ++roleN;
        }
        gw[0] = pillWidth(roleSum, roleN);
        gw[1] = pillWidth(calcBtnWidth(btnLine, c.plot) + calcBtnWidth(btnLp, c.plot)
                                  + calcBtnWidth(btnScatter, c.plot)
                                  + calcBtnWidth(btnAdd, c.plot),
                          4);
        const Qt::ToolButtonStyle colPropsSt = (c.settings == Qt::ToolButtonIconOnly)
                ? Qt::ToolButtonIconOnly
                : Qt::ToolButtonTextOnly;
        int settingsSum = calcBtnWidth(btnAddCol, c.settings)
                + calcBtnWidth(btnColProps, colPropsSt);
        int settingsN = 2;
        if (btnTools) {
            settingsSum += calcBtnWidth(btnTools, c.settings);
            ++settingsN;
        }
        gw[2] = pillWidth(settingsSum, settingsN);
    };

    // Check whether a specific row assignment keeps every row within availW.
    auto fitsLayout = [&](const int gw[3], const int ro[3]) -> bool {
        int rowW[3] = { 0, 0, 0 };
        int rowCnt[3] = { 0, 0, 0 };
        for (int g = 0; g < 3; ++g) {
            const int r = ro[g];
            if (rowCnt[r] > 0)
                rowW[r] += groupSpacing;
            rowW[r] += gw[g];
            ++rowCnt[r];
        }
        for (int r = 0; r < 3; ++r) {
            if (rowW[r] > availW)
                return false;
        }
        return true;
    };

    int chosen = 0;
    int rowOf[3] = { 0, 0, 0 };
    if (barW > 0) {
        int gw[3];
        bool matched = false;
        auto tryPass = [&](const int ro[3], bool allowFoldYErr, bool allowIconOnly) {
            for (int i = 0; i < cfgCount && !matched; ++i) {
                if (!allowFoldYErr && cfgs[i].foldYErr)
                    continue;
                if (!allowIconOnly
                    && (cfgs[i].plot == Qt::ToolButtonIconOnly
                        || cfgs[i].settings == Qt::ToolButtonIconOnly)) {
                    continue;
                }
                groupWidths(cfgs[i], gw);
                if (fitsLayout(gw, ro)) {
                    chosen = i;
                    rowOf[0] = ro[0];
                    rowOf[1] = ro[1];
                    rowOf[2] = ro[2];
                    matched = true;
                }
            }
        };

        const int singleRow[3] = { 0, 0, 0 };
        const int twoRowPlotWrap[3] = { 0, 1, 0 };
        const int twoRowSettingsWrap[3] = { 0, 0, 1 };
        const int threeRow[3] = { 0, 1, 2 };

        // Prefer wrapping to 2 readable rows over collapsing Tools/Plot buttons into bare icons.
        tryPass(singleRow, false, false);
        tryPass(twoRowPlotWrap, false, false);
        tryPass(twoRowSettingsWrap, false, false);
        tryPass(twoRowPlotWrap, true, false);
        tryPass(twoRowSettingsWrap, true, false);
        tryPass(threeRow, false, false);
        tryPass(threeRow, true, false);
        // Only fall back to IconOnly for narrow panes where labeled 2/3-row layouts cannot fit.
        tryPass(twoRowPlotWrap, false, true);
        tryPass(twoRowSettingsWrap, false, true);
        tryPass(twoRowPlotWrap, true, true);
        tryPass(twoRowSettingsWrap, true, true);
        tryPass(threeRow, true, true);
        if (!matched) {
            chosen = cfgCount - 1;
            rowOf[0] = 0;
            rowOf[1] = 1;
            rowOf[2] = 2;
        }
    }
    const Cfg &cfg = cfgs[chosen];

    if (rows[0] && rows[1] && rows[2] && groups[0] && groups[1] && groups[2]) {
        const QString assign = QStringLiteral("%1%2%3").arg(rowOf[0]).arg(rowOf[1]).arg(rowOf[2]);
        if (quickBar->property("wsRowAssign").toString() != assign) {
            quickBar->setProperty("wsRowAssign", assign);
            for (int r = 0; r < 3; ++r) {
                if (QLayout *lay = rows[r]->layout()) {
                    while (QLayoutItem *it = lay->takeAt(0))
                        delete it; // widgets themselves are re-added below
                }
            }
            for (int r = 0; r < 3; ++r) {
                auto *lay = qobject_cast<QHBoxLayout *>(rows[r]->layout());
                if (!lay)
                    continue;
                bool hasAny = false;
                for (int g = 0; g < 3; ++g) {
                    if (rowOf[g] != r)
                        continue;
                    if (g == 2 && hasAny)
                        lay->addStretch(1);
                    lay->addWidget(groups[g]);
                    groups[g]->show();
                    hasAny = true;
                }
                if (hasAny && rowOf[2] != r)
                    lay->addStretch(1);
                if (r > 0)
                    rows[r]->setVisible(hasAny);
            }
            quickBar->updateGeometry();
        }
    }

    if (btnYErr && btnYErr->isHidden() != cfg.foldYErr)
        btnYErr->setVisible(!cfg.foldYErr);
    if (btnLp && btnLp->isHidden())
        btnLp->setVisible(true);
    if (btnScatter && btnScatter->isHidden())
        btnScatter->setVisible(true);
    if (moreBtn && moreBtn->menu()) {
        for (QAction *act : moreBtn->menu()->actions()) {
            if (act && act->data().toInt() == int(SciDAVis::yErr))
                act->setVisible(cfg.foldYErr);
        }
    }

    const Qt::ToolButtonStyle colPropsStyle = cfg.settings;
    if (btnColProps && btnColProps->toolButtonStyle() != effectiveStyle(btnColProps, colPropsStyle))
        btnColProps->setToolButtonStyle(effectiveStyle(btnColProps, colPropsStyle));
    if (btnColProps) {
        if (btnColProps->toolButtonStyle() == Qt::ToolButtonIconOnly) {
            btnColProps->setMinimumWidth(0);
        } else {
            const int needW = qMax(80, calcBtnWidth(btnColProps, btnColProps->toolButtonStyle()));
            btnColProps->setMinimumWidth(needW);
        }
    }
    if (btnAddCol && btnAddCol->toolButtonStyle() != effectiveStyle(btnAddCol, cfg.settings))
        btnAddCol->setToolButtonStyle(effectiveStyle(btnAddCol, cfg.settings));
    if (btnTools && btnTools->toolButtonStyle() != effectiveStyle(btnTools, cfg.settings))
        btnTools->setToolButtonStyle(effectiveStyle(btnTools, cfg.settings));

    QToolButton *plotBtns[] = { btnLine, btnLp, btnScatter, btnAdd };
    for (QToolButton *pb : plotBtns) {
        if (pb && pb->toolButtonStyle() != effectiveStyle(pb, cfg.plot))
            pb->setToolButtonStyle(effectiveStyle(pb, cfg.plot));
    }

    QToolButton *textOnlyBtns[] = { btnX, btnY, btnYErr, moreBtn };
    for (QToolButton *tb : textOnlyBtns) {
        if (tb && tb->toolButtonStyle() != Qt::ToolButtonTextOnly)
            tb->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }

    // Icon-only buttons must still explain themselves.
    if (btnAddCol && btnAddCol->toolTip().isEmpty())
        btnAddCol->setToolTip(btnAddCol->text());
    if (btnTools && btnTools->toolTip().isEmpty())
        btnTools->setToolTip(btnTools->text());
    if (btnColProps && btnColProps->toolTip().isEmpty())
        btnColProps->setToolTip(btnColProps->text());

    QToolButton *visibleRow1[] = { btnX,       btnY,    btnYErr,    moreBtn,    btnLine,
                                   btnLp,      btnScatter, btnAdd,  btnAddCol,  btnTools,
                                   btnColProps };
    for (QToolButton *b : visibleRow1) {
        if (!b || b->isHidden())
            continue;
        const int minW = calcBtnWidth(b, b->toolButtonStyle());
        b->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
        if (b->minimumWidth() != minW)
            b->setMinimumWidth(minW);
    }

    if (lblFx) {
        lblFx->ensurePolished();
        QFont bf = lblFx->font();
        bf.setBold(true);
        const QFontMetrics fm(bf);
        const int fxW = fm.horizontalAdvance(lblFx->text()) + 10;
        lblFx->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        if (lblFx->minimumWidth() != fxW)
            lblFx->setMinimumWidth(fxW);
    }
}

} // namespace

#ifndef LEGACY_CODE_0_2_x
TableView::TableView(future::Table *table) : d_table(table)
#else
TableView::TableView(const QString &label, QWidget *parent, const QString name, Qt::WindowFlags f)
    : MyWidget(label, parent, name, f)
#endif
{
#ifndef LEGACY_CODE_0_2_x
    d_model = new TableModel(table);
    init();
#else
    d_model = NULL;
#endif
}

TableView::~TableView()
{
    delete d_model;
}

void TableView::setTable(future::Table *table)
{
    if (nullptr != table) {
        d_table = table;
        d_model = new TableModel(table);
        init();
        d_table->setView(this);
    }
}

void TableView::init()
{
    registerTableViewTranslations();
    QWidget *d_main_widget = new QWidget();
    QVBoxLayout *rootVBox = new QVBoxLayout(d_main_widget);
    rootVBox->setSpacing(0);
    rootVBox->setContentsMargins(0, 0, 0, 0);

    initWorksheetQuickBar(d_main_widget);
    if (d_quick_bar)
        rootVBox->addWidget(d_quick_bar);

    d_main_layout = new QHBoxLayout();
    d_main_layout->setSpacing(0);
    d_main_layout->setContentsMargins(0, 0, 0, 0);
    rootVBox->addLayout(d_main_layout, 1);

    initOriginWorksheetTabBar(d_main_widget);
    if (d_origin_tab_bar)
        rootVBox->addWidget(d_origin_tab_bar);

    d_view_widget = new TableViewWidget(this);
    d_view_widget->setObjectName(QStringLiteral("ToriTableViewWidget"));
    d_corner_btn = d_view_widget->findChild<QAbstractButton *>(QString(),
                                                               Qt::FindDirectChildrenOnly);
    if (d_corner_btn)
        d_corner_btn->installEventFilter(this);
    auto &settings = ApplicationWindow::getSettings();
    settings.beginGroup("[Table]");
    int defaultRowHeight = qMax(27, settings.value("DefaultRowHeight", 27).toInt());
    settings.endGroup();
    d_view_widget->verticalHeader()->setDefaultSectionSize(defaultRowHeight);
    auto syncVerticalHeaderPerfMode = [this]() {
        if (!d_view_widget || !d_view_widget->verticalHeader() || !d_model)
            return;
        QHeaderView *vh = d_view_widget->verticalHeader();
        const QHeaderView::ResizeMode wantMode =
                (d_model->rowCount() > 10000) ? QHeaderView::Fixed : QHeaderView::Interactive;
        if (vh->count() == 0 || vh->sectionResizeMode(0) != wantMode)
            vh->setSectionResizeMode(wantMode);
    };
    if (d_model && d_model->rowCount() > 10000)
        d_view_widget->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    d_view_widget->setModel(d_model);
    syncVerticalHeaderPerfMode();
    if (d_model) {
        connect(d_model, &QAbstractItemModel::rowsInserted, this,
                [syncVerticalHeaderPerfMode](const QModelIndex &, int, int) {
                    syncVerticalHeaderPerfMode();
                });
        connect(d_model, &QAbstractItemModel::rowsRemoved, this,
                [syncVerticalHeaderPerfMode](const QModelIndex &, int, int) {
                    syncVerticalHeaderPerfMode();
                });
        connect(d_model, &QAbstractItemModel::modelReset, this, [this, syncVerticalHeaderPerfMode]() {
            syncVerticalHeaderPerfMode();
            updateSelectionStats();
        });
        connect(d_model, &QAbstractItemModel::dataChanged, this,
                [this](const QModelIndex &, const QModelIndex &) {
                    if (d_view_widget && d_view_widget->selectionModel()
                        && d_view_widget->selectionModel()->hasSelection()) {
                        updateSelectionStats();
                    }
                });
        connect(d_model, &TableModel::statusHintRequested, this,
                [this](const QString &msg, int timeoutMs) {
                    if (ApplicationWindow *app = findOwningAppWindow(this)) {
                        if (app->statusBar())
                            app->statusBar()->showMessage(msg, timeoutMs);
                    }
                });
    }
    connect(d_view_widget, SIGNAL(advanceCell()), this, SLOT(advanceCell()));
    d_main_layout->addWidget(d_view_widget);

    d_horizontal_header = new TableDoubleHeaderView();
#if QT_VERSION >= 0x050000
    d_horizontal_header->setSectionsClickable(true);
#else
    d_horizontal_header->setClickable(true);
#endif
    d_horizontal_header->setHighlightSections(true);
    d_view_widget->setHorizontalHeader(d_horizontal_header);

    d_hide_button = new QToolButton();
    d_hide_button->setArrowType(Qt::LeftArrow);
    d_hide_button->setSizePolicy(QSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding));
    d_hide_button->setCheckable(false);
    d_hide_button->hide();
    d_main_layout->addWidget(d_hide_button);
    connect(d_hide_button, SIGNAL(pressed()), this, SLOT(toggleControlTabBar()));
    d_control_tabs = new QWidget();
    ui.setupUi(d_control_tabs);
    {
        QWidget *lnRow = new QWidget(ui.description_tab);
        QHBoxLayout *lnLay = new QHBoxLayout(lnRow);
        lnLay->setContentsMargins(0, 0, 0, 0);
        d_long_name_label = new QLabel(tr("Long Name:"), lnRow);
        d_long_name_label->setWordWrap(false);
        d_long_name_edit = new QLineEdit(lnRow);
        lnLay->addWidget(d_long_name_label);
        lnLay->addWidget(d_long_name_edit);
        ui.verticalLayout->insertWidget(2, lnRow);

        QWidget *uRow = new QWidget(ui.description_tab);
        QHBoxLayout *uLay = new QHBoxLayout(uRow);
        uLay->setContentsMargins(0, 0, 0, 0);
        d_units_label = new QLabel(tr("Units:"), uRow);
        d_units_label->setWordWrap(false);
        d_units_edit = new QLineEdit(uRow);
        uLay->addWidget(d_units_label);
        uLay->addWidget(d_units_edit);
        ui.verticalLayout->insertWidget(3, uRow);

        d_long_name_edit->installEventFilter(this);
        d_units_edit->installEventFilter(this);
        d_last_desc_edit = d_units_edit;

        QWidget *symBar = new QWidget(ui.description_tab);
        symBar->setObjectName(QStringLiteral("TableDescSymbolBar"));
        QGridLayout *symGrid = new QGridLayout(symBar);
        symGrid->setContentsMargins(0, 1, 0, 1);
        symGrid->setHorizontalSpacing(2);
        symGrid->setVerticalSpacing(2);

        struct WsSymSpec {
            const char *label;
            const char *insertText;
            int subSupMode; // 0=literal, 1=sub, 2=sup
            bool preferUnits;
        };
        static const WsSymSpec kWsSyms[] = {
            { "\xCF\x83", "\xCF\x83", 0, false },                   // σ
            { "\xCE\xB5", "\xCE\xB5", 0, false },                   // ε
            { "2\xCE\xB8", "2\xCE\xB8", 0, false },                 // 2θ
            { "\xCE\xBCm", "\xCE\xBCm", 0, true },                  // μm
            { "\xC2\xB0""C", "\xC2\xB0""C", 0, true },              // °C
            { "\xC3\x85", "\xC3\x85", 0, true },                    // Å
            { "\xC2\xB1", "\xC2\xB1", 0, false },                   // ±
            { "\xC2\xB0", "\xC2\xB0", 0, true },                    // °
            { "cm\xE2\x81\xBB\xC2\xB9", "cm\xE2\x81\xBB\xC2\xB9", 0, true }, // cm⁻¹
            { "x\xE2\x82\x82", "", 1, false },                      // x₂
            { "x\xC2\xB2", "", 2, false },                          // x²
        };
        for (int si = 0; si < int(sizeof(kWsSyms) / sizeof(kWsSyms[0])); ++si) {
            const auto &sp = kWsSyms[si];
            QToolButton *tb = new QToolButton(symBar);
            tb->setObjectName(QStringLiteral("TableDescSymBtn_%1").arg(si));
            tb->setProperty("tgSymSubSupMode", sp.subSupMode);
            tb->setText(QString::fromUtf8(sp.label));
            tb->setAutoRaise(true);
            tb->setFocusPolicy(Qt::NoFocus);
            tb->setFixedHeight(26);
            tb->setStyleSheet(QStringLiteral(
                    "QToolButton { border: 1px solid #CBD5E1; border-radius: 3px;"
                    " background: #F8FAFC; color: #1E293B; padding: 0px 4px; font-size: 10.5pt; }"
                    "QToolButton:hover { background: #DBEAFE; border-color: #60A5FA; }"));
            const QString ins = QString::fromUtf8(sp.insertText);
            const int mode = sp.subSupMode;
            const bool prefUnits = sp.preferUnits;
            connect(tb, &QToolButton::clicked, this, [this, ins, mode, prefUnits]() {
                QWidget *target = nullptr;
                QWidget *fw = QApplication::focusWidget();
                if (fw == d_long_name_edit || fw == d_units_edit || fw == ui.comment_box)
                    target = fw;
                else if (d_last_desc_edit)
                    target = d_last_desc_edit.data();
                if (!target)
                    target = prefUnits ? static_cast<QWidget *>(d_units_edit)
                                       : static_cast<QWidget *>(d_long_name_edit);
                applyUnicodeSymbolOrSubSupToEditor(target, ins, mode);
                if (!d_updating_ui && (target == d_long_name_edit || target == d_units_edit))
                    applyDescription();
            });
            symGrid->addWidget(tb, si / 6, si % 6);
        }
        symGrid->setColumnStretch(6, 1);
        ui.verticalLayout->insertWidget(4, symBar);
    }
    QLabel *shortLabels[] = { ui.name_label,       ui.comment_label,
                              ui.type_label,       ui.format_label,
                              ui.format_label2,    ui.digits_label,
                              ui.date_time_interval_label, ui.date_time_0_label };
    for (QLabel *lbl : shortLabels) {
        if (lbl)
            lbl->setWordWrap(false);
    }
    // Simplify ControlTabs side panel (A2-5): keep only Type & Format tab visible,
    // while keeping description_tab and formula_tab alive as hidden children of
    // d_control_tabs so Table.cpp / TableStatistics.cpp ui.* pointers stay valid.
    if (ui.tab_widget) {
        if (ui.description_tab) {
            const int idx = ui.tab_widget->indexOf(ui.description_tab);
            if (idx >= 0)
                ui.tab_widget->removeTab(idx);
            ui.description_tab->setParent(d_control_tabs);
            ui.description_tab->hide();
        }
        if (ui.formula_tab) {
            const int idx = ui.tab_widget->indexOf(ui.formula_tab);
            if (idx >= 0)
                ui.tab_widget->removeTab(idx);
            ui.formula_tab->setParent(d_control_tabs);
            ui.formula_tab->hide();
        }
        if (ui.format_tab)
            ui.tab_widget->setCurrentWidget(ui.format_tab);
    }
    d_control_tabs->hide();
    d_main_layout->addWidget(d_control_tabs);

    d_delegate = new TableItemDelegate(d_view_widget);
    d_view_widget->setItemDelegate(d_delegate);

    d_view_widget->setSizePolicy(QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding));
    d_main_layout->setStretchFactor(d_view_widget, 1);

    setSizePolicy(QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding));

    d_view_widget->setFocusPolicy(Qt::StrongFocus);
    setFocusPolicy(Qt::StrongFocus);
    setFocus();
#if QT_VERSION >= 0x040300
    d_view_widget->setCornerButtonEnabled(true);
#endif

    d_view_widget->setSelectionMode(QAbstractItemView::ExtendedSelection);

    QHeaderView *v_header = d_view_widget->verticalHeader();
#if QT_VERSION >= 0x050000
    v_header->setSectionResizeMode(QHeaderView::Interactive);
    v_header->setSectionsMovable(false);
    d_horizontal_header->setSectionResizeMode(QHeaderView::Interactive);
    d_horizontal_header->setSectionsMovable(true);
#else
    v_header->setResizeMode(QHeaderView::Interactive);
    v_header->setMovable(false);
    d_horizontal_header->setResizeMode(QHeaderView::Interactive);
    d_horizontal_header->setMovable(true);
#endif
    connect(d_horizontal_header, SIGNAL(sectionMoved(int, int, int)), this,
            SLOT(handleHorizontalSectionMoved(int, int, int)));
    connect(d_horizontal_header, SIGNAL(sectionDoubleClicked(int)), this,
            SLOT(handleHorizontalHeaderDoubleClicked(int)));

    d_horizontal_header->setDefaultSectionSize(future::Table::defaultColumnWidth());

    v_header->installEventFilter(this);
    d_horizontal_header->installEventFilter(this);
    d_view_widget->installEventFilter(this);
    if (d_view_widget->viewport()) {
        d_view_widget->viewport()->setMouseTracking(true);
        d_view_widget->viewport()->installEventFilter(this);
    }

    connect(d_model, SIGNAL(headerDataChanged(Qt::Orientation, int, int)), d_view_widget,
            SLOT(updateHeaderGeometry(Qt::Orientation, int, int)));
    connect(d_model, SIGNAL(headerDataChanged(Qt::Orientation, int, int)), this,
            SLOT(handleHeaderDataChanged(Qt::Orientation, int, int)));
    connect(d_table, SIGNAL(aspectDescriptionChanged(const AbstractAspect *)), this,
            SLOT(handleAspectDescriptionChanged(const AbstractAspect *)));
    connect(d_table, SIGNAL(aspectAdded(const AbstractAspect *)), this,
            SLOT(handleAspectAdded(const AbstractAspect *)));
    connect(d_table, SIGNAL(aspectAboutToBeRemoved(const AbstractAspect *, int)), this,
            SLOT(handleAspectAboutToBeRemoved(const AbstractAspect *, int)));

    this->setWidget(d_main_widget);
    rereadSectionSizes();

    // keyboard shortcuts
    QShortcut *sel_all =
            new QShortcut(QKeySequence(tr("Ctrl+A", "Table: select all")), d_view_widget,
                          nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(sel_all, SIGNAL(activated()), d_view_widget, SLOT(selectAll()));

    connect(ui.type_box, SIGNAL(currentIndexChanged(int)), this, SLOT(updateFormatBox()));
    connect(ui.format_box, SIGNAL(currentIndexChanged(int)), this, SLOT(updateTypeInfo()));
    connect(ui.formatLineEdit, SIGNAL(textEdited(const QString)), this,
            SLOT(handleFormatLineEditChange()));
    connect(ui.digits_box, SIGNAL(valueChanged(int)), this, SLOT(updateTypeInfo()));
    connect(ui.thousands_check, SIGNAL(toggled(bool)), this, SLOT(updateTypeInfo()));
    if (ui.format_box)
        ui.format_box->setAccessibleName(tr("Column display format selector"));
    if (ui.digits_box)
        ui.digits_box->setAccessibleName(tr("Displayed numeric digits or decimal places"));
    if (ui.thousands_check)
        ui.thousands_check->setAccessibleName(tr("Use thousands separator in numeric display"));
    connect(ui.previous_column_button, SIGNAL(clicked()), this, SLOT(goToPreviousColumn()));
    connect(ui.next_column_button, SIGNAL(clicked()), this, SLOT(goToNextColumn()));
    retranslateStrings();

    QItemSelectionModel *sel_model = d_view_widget->selectionModel();

    connect(sel_model, SIGNAL(currentColumnChanged(const QModelIndex &, const QModelIndex &)), this,
            SLOT(currentColumnChanged(const QModelIndex &, const QModelIndex &)));
    connect(sel_model, SIGNAL(selectionChanged(const QItemSelection &, const QItemSelection &)),
            this, SLOT(selectionChanged(const QItemSelection &, const QItemSelection &)));
    connect(ui.button_set_description, SIGNAL(clicked()), this, SLOT(applyDescription()));
    connect(ui.button_set_type, SIGNAL(clicked()), this, SLOT(applyType()));

    connect(ui.name_edit, &QLineEdit::editingFinished, this, [this]() {
        if (!d_updating_ui)
            applyDescription();
    });
    if (d_long_name_edit) {
        connect(d_long_name_edit, &QLineEdit::editingFinished, this, [this]() {
            if (!d_updating_ui)
                applyDescription();
        });
    }
    if (d_units_edit) {
        connect(d_units_edit, &QLineEdit::editingFinished, this, [this]() {
            if (!d_updating_ui)
                applyDescription();
        });
    }
    if (ui.comment_box) {
        ui.comment_box->installEventFilter(this);
        connect(ui.comment_box, &QTextEdit::textChanged, this, [this]() {
            if (!d_updating_ui)
                d_comment_dirty = true;
        });
    }
    connect(ui.type_box, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
        if (!d_updating_ui) {
            updateFormatBox();
            updateTypeInfo();
            applyType();
        }
    });
    connect(ui.format_box, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
        if (!d_updating_ui) {
            updateTypeInfo();
            applyType();
        }
    });
    connect(ui.digits_box, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        if (!d_updating_ui)
            applyType();
    });
    connect(ui.thousands_check, &QCheckBox::toggled, this, [this](bool) {
        if (!d_updating_ui)
            applyType();
    });
    connect(ui.formatLineEdit, &QLineEdit::editingFinished, this, [this]() {
        if (!d_updating_ui)
            applyType();
    });

    if (d_table && d_table->columnCount() > 0) {
        if (!d_table->currentColumn())
            d_table->setCurrentColumn(0);
        setColumnForControlTabs(0);
    }
    syncQuickBarState();
    if (qApp && qApp->property("_tg_origin_pro_ui_style").toBool())
        setOriginProStyle(true);
}

void TableView::setOriginProStyle(bool enabled)
{
    d_origin_pro_style = enabled;
    if (d_quick_bar)
        d_quick_bar->setVisible(!enabled);
    if (d_origin_tab_bar)
        syncOriginWorksheetTabBar();
    if (ui.type_box && ui.type_box->count() > 0) {
        QScopedValueRollback<bool> guard(d_updating_ui, true);
        ui.type_box->setItemText(0, enabled ? tr("Text & Numeric") : tr("Numeric"));
    }
    if (d_model)
        d_model->setProperty("_tg_origin_pro_style", enabled);
    if (d_horizontal_header) {
        // Qt gives a new default width to every column at once: put their own widths back.
        QVector<int> widths(d_horizontal_header->count());
        for (int i = 0; i < widths.size(); ++i)
            widths[i] = d_horizontal_header->sectionSize(i);
        {
            const QSignalBlocker blocker(d_horizontal_header);
            d_horizontal_header->setDefaultSectionSize(
                    enabled ? qMax(135, future::Table::defaultColumnWidth())
                            : future::Table::defaultColumnWidth());
            for (int i = 0; i < widths.size(); ++i)
                d_horizontal_header->resizeSection(i, widths.at(i));
        }
        d_horizontal_header->setOriginProStyle(enabled);
    }
    if (d_view_widget) {
        if (enabled) {
            d_view_widget->setStyleSheet(QStringLiteral(
                    "QTableView#ToriTableViewWidget {"
                    "  background-color: #A0A0A0;"
                    "  alternate-background-color: #FFFFFF;"
                    "  gridline-color: #CBD2DC;"
                    "  border: 1px solid #BFC6D1;"
                    "  selection-background-color: #D6E6F9;"
                    "  selection-color: #0F172A;"
                    "}"
                    "QTableView#ToriTableViewWidget::item:selected {"
                    "  background-color: #D6E6F9;"
                    "  color: #0F172A;"
                    "}"
                    "QTableView#ToriTableViewWidget QHeaderView:horizontal {"
                    "  background-color: #A0A0A0;"
                    "}"
                    "QTableView#ToriTableViewWidget QHeaderView:vertical {"
                    "  background-color: #A0A0A0;"
                    "}"));
        } else {
            d_view_widget->setStyleSheet(QString());
        }
    }
    if (d_table && d_horizontal_header) {
        QScopedValueRollback<bool> progGuard(d_programmatic_col_resize, true);
        const int cols = d_table->columnCount();
        if (enabled) {
            for (int i = 0; i < cols; ++i) {
                const Column *colPtr = d_table->column(i);
                if (!colPtr || d_origin_manual_resized_cols.contains(colPtr))
                    continue;
                const int curW = d_horizontal_header->sectionSize(i);
                if (!d_saved_pre_origin_col_widths.contains(colPtr))
                    d_saved_pre_origin_col_widths.insert(colPtr, curW);
                if (curW < 135) {
                    d_table->setColumnWidth(i, 135);
                    d_horizontal_header->resizeSection(i, 135);
                }
                autoExpandColumnWidthForHeader(i, false);
            }
        } else {
            for (int i = 0; i < cols; ++i) {
                const Column *colPtr = d_table->column(i);
                if (!colPtr || d_origin_manual_resized_cols.contains(colPtr))
                    continue;
                auto it = d_saved_pre_origin_col_widths.constFind(colPtr);
                if (it != d_saved_pre_origin_col_widths.constEnd()) {
                    const int restoredW = it.value();
                    d_table->setColumnWidth(i, restoredW);
                    d_horizontal_header->resizeSection(i, restoredW);
                }
            }
            d_saved_pre_origin_col_widths.clear();
        }
    }
    updateCornerLabelsMinWidth();
    if (d_corner_btn)
        d_corner_btn->update();
    if (d_view_widget && d_view_widget->viewport()) {
        if (enabled) {
            d_view_widget->viewport()->setToolTip(
                    tr("Paste data from Excel (Ctrl+V) or drag and drop a CSV / Excel (.xlsx) file here"));
        } else {
            d_view_widget->viewport()->setToolTip(QString());
        }
        QWidget *vp = d_view_widget->viewport();
        static const char *const kHintNames[] = {
            "ToriEmptyTableHintLabel",
            "ToriEmptyTableActions",
            "ToriPlotThisDataBar",
        };
        for (const char *objName : kHintNames) {
            for (QWidget *w : vp->findChildren<QWidget *>(QString::fromLatin1(objName),
                                                           Qt::FindDirectChildrenOnly)) {
                if (!w)
                    continue;
                if (enabled) {
                    w->installEventFilter(this);
                    if (w->isVisible()) {
                        w->setProperty("_tg_hidden_by_origin_style", true);
                        w->hide();
                    }
                } else if (w->property("_tg_hidden_by_origin_style").toBool()) {
                    w->setProperty("_tg_hidden_by_origin_style", false);
                    w->show();
                }
            }
        }
        vp->update();
    }
    for (QFrame *bar : findChildren<QFrame *>(QStringLiteral("ToriPlotThisDataBar"))) {
        if (!bar)
            continue;
        if (enabled) {
            bar->installEventFilter(this);
            if (bar->isVisible()) {
                bar->setProperty("_tg_hidden_by_origin_style", true);
                bar->hide();
            }
        } else if (bar->property("_tg_hidden_by_origin_style").toBool()) {
            bar->setProperty("_tg_hidden_by_origin_style", false);
            bar->show();
        }
    }
}

void TableView::rereadSectionSizes()
{
    disconnect(d_horizontal_header, SIGNAL(sectionResized(int, int, int)), this,
               SLOT(handleHorizontalSectionResized(int, int, int)));

    if (d_table) {
        const int defaultW = future::Table::defaultColumnWidth();
        const int minW = d_origin_pro_style ? qMax(135, defaultW) : defaultW;
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++) {
            int storedW = d_table->columnWidth(i);
            const Column *colPtr = d_table->column(i);
            if (d_origin_pro_style && storedW < minW
                && (!colPtr || !d_origin_manual_resized_cols.contains(colPtr))) {
                storedW = minW;
                d_table->setColumnWidth(i, storedW);
            }
            d_horizontal_header->resizeSection(i, storedW);
            if (storedW <= minW)
                autoExpandColumnWidthForHeader(i, false);
        }
    }

    connect(d_horizontal_header, SIGNAL(sectionResized(int, int, int)), this,
            SLOT(handleHorizontalSectionResized(int, int, int)));
}

void TableView::autoExpandColumnWidthForHeader(int col, bool fitDataCellsToo)
{
    if (!d_table || !d_horizontal_header || !d_model || col < 0 || col >= d_table->columnCount())
        return;

    const Column *colPtr = d_table->column(col);
    if (!colPtr)
        return;
    if (!fitDataCellsToo && d_origin_pro_style && d_origin_manual_resized_cols.contains(colPtr))
        return;

    const QFont baseFont = d_horizontal_header->font();
    const QFontMetrics fm(baseFont);
    QFont boldFont = baseFont;
    boldFont.setWeight(QFont::DemiBold);
    const QFontMetrics boldFm(boldFont);

    const QString topText = d_model->headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
    int neededW = fm.horizontalAdvance(topText) + 38; // type icon + header padding

    const QString ln = colPtr->longName().trimmed();
    if (!ln.isEmpty())
        neededW = qMax(neededW, boldFm.horizontalAdvance(ln) + 18);

    const QString u = colPtr->units().trimmed();
    if (!u.isEmpty())
        neededW = qMax(neededW, fm.horizontalAdvance(u) + 18);

    if (d_origin_pro_style) {
        QString cmt = colPtr->comment().trimmed();
        cmt.replace(QLatin1String("\r\n"), QLatin1String(" "));
        cmt.replace(QLatin1Char('\r'), QLatin1Char(' '));
        cmt.replace(QLatin1Char('\n'), QLatin1Char(' '));
        if (!cmt.isEmpty() && cmt != ln)
            neededW = qMax(neededW, fm.horizontalAdvance(cmt) + 18);

        QString fx;
        const QList<Interval<int>> fIntervals = colPtr->formulaIntervals();
        for (const Interval<int> &iv : fIntervals) {
            const QString f = colPtr->formula(iv.start()).trimmed();
            if (!f.isEmpty()) {
                fx = f;
                break;
            }
        }
        if (fx.isEmpty())
            fx = colPtr->formula(0).trimmed();
        if (!fx.isEmpty())
            neededW = qMax(neededW, fm.horizontalAdvance(fx) + 38);
    }

    if (fitDataCellsToo && d_view_widget)
        neededW = qMax(neededW, d_view_widget->sizeHintForColumn(col) + 14);

    const int minW = d_origin_pro_style ? qMax(135, future::Table::defaultColumnWidth())
                                        : future::Table::defaultColumnWidth();
    const int maxAutoW = fitDataCellsToo ? 320 : (d_origin_pro_style ? 260 : 220);
    const int currentW = d_horizontal_header->sectionSize(col);
    const int nextW = fitDataCellsToo ? qBound(minW, neededW, maxAutoW)
                                      : qMax(d_origin_pro_style ? qMax(minW, currentW) : currentW,
                                             qMin(maxAutoW, neededW));
    if (nextW != currentW) {
        QScopedValueRollback<bool> progGuard(d_programmatic_col_resize, true);
        QSignalBlocker blockHdr(d_horizontal_header);
        d_table->setColumnWidth(col, nextW);
        d_horizontal_header->resizeSection(col, nextW);
    }
}

void TableView::setColumnWidth(int col, int width)
{
    d_horizontal_header->resizeSection(col, width);
}

void TableView::showColumnWidth(int col, int width)
{
    const QSignalBlocker blocker(d_horizontal_header);
    d_horizontal_header->resizeSection(col, width);
    d_horizontal_header->scheduleRefresh();
}

int TableView::columnWidth(int col) const
{
    return d_horizontal_header->sectionSize(col);
}

void TableView::handleHorizontalSectionResized(int logicalIndex, int, int newSize)
{
    static bool inside = false;
    if (d_table) {
        if (!d_programmatic_col_resize && d_origin_pro_style) {
            if (const Column *colPtr = d_table->column(logicalIndex))
                d_origin_manual_resized_cols.insert(colPtr);
        }
        d_table->setColumnWidth(logicalIndex, newSize);
        if (inside)
            return;
        inside = true;

        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++) {
            if (isColumnSelected(i, true)) {
                if (!d_programmatic_col_resize && d_origin_pro_style) {
                    if (const Column *selCol = d_table->column(i))
                        d_origin_manual_resized_cols.insert(selCol);
                }
                d_horizontal_header->resizeSection(i, newSize);
            }
        }
    }

    inside = false;
}

void TableView::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateStrings();
    MyWidget::changeEvent(event);
}

void TableView::retranslateStrings()
{
    ScopedUiFlagGuard guard(d_updating_ui);
    if (d_hide_button) {
        const QString hideTip = tr("Show/hide control tabs");
        d_hide_button->setToolTip(hideTip);
        d_hide_button->setAccessibleName(hideTip);
    }
    ui.retranslateUi(d_control_tabs);
    if (ui.previous_column_button)
        ui.previous_column_button->setAccessibleName(ui.previous_column_button->toolTip());
    if (ui.next_column_button)
        ui.next_column_button->setAccessibleName(ui.next_column_button->toolTip());
    if (ui.format_box)
        ui.format_box->setAccessibleName(tr("Column display format selector"));
    if (ui.digits_box)
        ui.digits_box->setAccessibleName(tr("Displayed numeric digits or decimal places"));
    if (ui.thousands_check)
        ui.thousands_check->setAccessibleName(tr("Use thousands separator in numeric display"));
    for (QTabBar *tb : findChildren<QTabBar *>()) {
        if (!tb)
            continue;
        if (auto *leftB = tb->findChild<QAbstractButton *>(QStringLiteral("ScrollLeftButton"))) {
            const QString txt = QCoreApplication::translate("QTabBar", "Scroll Left");
            leftB->setAccessibleName(txt);
            if (!leftB->toolTip().isEmpty())
                leftB->setToolTip(txt);
        }
        if (auto *rightB = tb->findChild<QAbstractButton *>(QStringLiteral("ScrollRightButton"))) {
            const QString txt = QCoreApplication::translate("QTabBar", "Scroll Right");
            rightB->setAccessibleName(txt);
            if (!rightB->toolTip().isEmpty())
                rightB->setToolTip(txt);
        }
    }
    if (d_view_widget && d_view_widget->viewport()) {
        if (d_origin_pro_style) {
            d_view_widget->viewport()->setToolTip(
                    tr("Paste data from Excel (Ctrl+V) or drag and drop a CSV / Excel (.xlsx) file here"));
        } else {
            d_view_widget->viewport()->setToolTip(QString());
        }
    }
    if (d_long_name_label) {
        d_long_name_label->setText(tr("Long Name:"));
        d_long_name_label->setWordWrap(false);
    }
    if (d_units_label) {
        d_units_label->setText(tr("Units:"));
        d_units_label->setWordWrap(false);
    }
    QLabel *shortLabels[] = { ui.name_label,       ui.comment_label,
                              ui.type_label,       ui.format_label,
                              ui.format_label2,    ui.digits_label,
                              ui.date_time_interval_label, ui.date_time_0_label };
    for (QLabel *lbl : shortLabels) {
        if (lbl)
            lbl->setWordWrap(false);
    }

    if (ui.description_tab) {
        for (QToolButton *tb : ui.description_tab->findChildren<QToolButton *>()) {
            if (!tb || !tb->property("tgSymSubSupMode").isValid())
                continue;
            const int mode = tb->property("tgSymSubSupMode").toInt();
            QString tip;
            if (mode == 1)
                tip = tr("Unicode Subscript (select digits or insert \xE2\x82\x82)");
            else if (mode == 2)
                tip = tr("Unicode Superscript (select digits or insert \xC2\xB2)");
            else
                tip = tr("Insert Materials Science Symbol / Unit");
            tb->setToolTip(tip);
            tb->setAccessibleName(tip);
        }
    }

    auto setRoleStrings = [](QToolButton *btn, const QString &text, const QString &tip) {
        if (!btn)
            return;
        btn->setText(text);
        btn->setToolTip(tip);
        btn->setAccessibleName(tip);
    };
    setRoleStrings(d_btn_role_x, QStringLiteral("X"), tr("Set selected column(s) as X (Abscissa)"));
    setRoleStrings(d_btn_role_y, QStringLiteral("Y"), tr("Set selected column(s) as Y (Ordinate)"));
    setRoleStrings(d_btn_role_yerr, QString::fromUtf8("\xC2\xB1Y"),
                   tr("Set selected column(s) as Y Error"));
    setRoleStrings(d_btn_role_xerr, tr("\xC2\xB1xErr"), tr("Set selected column(s) as X Error"));
    setRoleStrings(d_btn_role_z, QStringLiteral("Z"), tr("Set selected column(s) as Z"));
    setRoleStrings(d_btn_role_label, tr("Label"), tr("Set selected column(s) as Text Label"));
    setRoleStrings(d_btn_role_none, tr("Disregard"),
                   tr("Set selected column(s) as Disregard (None)"));
    if (d_lbl_quick_fx)
        d_lbl_quick_fx->setText(QStringLiteral("F(x) ="));
    if (d_edit_quick_fx) {
        d_edit_quick_fx->setPlaceholderText(tr("e.g. col(\"1\")*2 (Enter)"));
        const QString tip =
                tr("Enter formula for selected column(s) and press Enter to recalculate");
        d_edit_quick_fx->setToolTip(tip);
        d_edit_quick_fx->setAccessibleName(tip);
    }
    if (d_btn_quick_plot_lp) {
        d_btn_quick_plot_lp->setIcon(
                IconLoader::duotoneIcon(QStringLiteral("plot-line-symbol"), 16, false));
        d_btn_quick_plot_lp->setText(tr("Line+Sym"));
        d_btn_quick_plot_lp->setAccessibleName(tr("Line+Sym"));
        d_btn_quick_plot_lp->setToolTip(
                tr("Plot Line + Symbol graph (uses selected Y or all Y columns)"));
    }
    if (d_btn_quick_plot_scatter) {
        d_btn_quick_plot_scatter->setIcon(
                IconLoader::duotoneIcon(QStringLiteral("plot-scatter"), 16, false));
        d_btn_quick_plot_scatter->setText(tr("Scatter"));
        d_btn_quick_plot_scatter->setAccessibleName(tr("Scatter"));
        d_btn_quick_plot_scatter->setToolTip(
                tr("Plot Scatter graph (uses selected Y or all Y columns)"));
    }
    if (d_btn_quick_plot_line) {
        d_btn_quick_plot_line->setIcon(
                IconLoader::duotoneIcon(QStringLiteral("plot-line"), 16, false));
        d_btn_quick_plot_line->setText(tr("Line"));
        d_btn_quick_plot_line->setAccessibleName(tr("Line"));
        d_btn_quick_plot_line->setToolTip(
                tr("Plot Line graph (uses selected Y or all Y columns)"));
    }
    if (d_btn_quick_add_graph) {
        d_btn_quick_add_graph->setIcon(
                IconLoader::duotoneIcon(QStringLiteral("new-graph"), 16, false));
        d_btn_quick_add_graph->setText(tr("Add to Graph"));
        d_btn_quick_add_graph->setAccessibleName(tr("Add to Graph"));
        d_btn_quick_add_graph->setToolTip(
                tr("Add selected Y column(s) (or all Y columns) to most recent graph"));
    }
    if (d_btn_quick_fx_col) {
        d_btn_quick_fx_col->setText(tr("Col"));
        const QString tip = tr("Insert column reference col(\"...\")");
        d_btn_quick_fx_col->setToolTip(tip);
        d_btn_quick_fx_col->setAccessibleName(tip);
    }
    if (d_btn_quick_fx_func) {
        d_btn_quick_fx_func->setText(tr("Func"));
        const QString tip = tr("Insert mathematical function");
        d_btn_quick_fx_func->setToolTip(tip);
        d_btn_quick_fx_func->setAccessibleName(tip);
    }
    if (d_btn_quick_fx_apply) {
        d_btn_quick_fx_apply->setText(QString::fromUtf8("\xE2\x9C\x93"));
        const QString tip = tr("Apply formula (Enter)");
        d_btn_quick_fx_apply->setToolTip(tip);
        d_btn_quick_fx_apply->setAccessibleName(tip);
    }
    if (d_btn_quick_fx_cancel) {
        d_btn_quick_fx_cancel->setText(QString::fromUtf8("\xC3\x97"));
        const QString tip = tr("Discard formula edits (Esc)");
        d_btn_quick_fx_cancel->setToolTip(tip);
        d_btn_quick_fx_cancel->setAccessibleName(tip);
    }
    updateCornerLabelsMinWidth();
    if (d_corner_btn)
        d_corner_btn->update();
    if (d_origin_tab_bar)
        d_origin_tab_bar->setAccessibleName(tr("Worksheet Tab Bar"));
    if (d_origin_sheet_prev_btn) {
        d_origin_sheet_prev_btn->setToolTip(tr("Previous Sheet"));
        d_origin_sheet_prev_btn->setAccessibleName(tr("Previous Sheet"));
    }
    if (d_origin_sheet_next_btn) {
        d_origin_sheet_next_btn->setToolTip(tr("Next Sheet"));
        d_origin_sheet_next_btn->setAccessibleName(tr("Next Sheet"));
    }
    if (d_origin_sheet_add_btn) {
        d_origin_sheet_add_btn->setToolTip(tr("Add New Sheet"));
        d_origin_sheet_add_btn->setAccessibleName(tr("Add New Sheet"));
    }
    syncOriginWorksheetTabBar();
    if (d_quick_bar) {
        if (QToolButton *btnAddCol = d_quick_bar->findChild<QToolButton *>(
                    QStringLiteral("WorksheetQuickAddColumnBtn"))) {
            btnAddCol->setIcon(
                    IconLoader::duotoneIcon(QStringLiteral("add-column"), 14, false));
            btnAddCol->setIconSize(QSize(14, 14));
            btnAddCol->setText(tr("+ Add Column"));
            const QString tip = tr("Append a new Y column to this worksheet");
            btnAddCol->setToolTip(tip);
            btnAddCol->setAccessibleName(tip);
        }
    }
    if (d_quick_bar) {
        if (QToolButton *btnTools = d_quick_bar->findChild<QToolButton *>(
                    QStringLiteral("WorksheetQuickToolsBtn"))) {
            btnTools->setIcon(IconLoader::duotoneIcon(QStringLiteral("toolbars"), 14, false));
            btnTools->setIconSize(QSize(14, 14));
            btnTools->setText(tr("Tools"));
            const QString tip = tr("Worksheet Tools (Find/Replace, Fill Down, Re-import)");
            btnTools->setToolTip(tip);
            btnTools->setAccessibleName(tip);
            if (QMenu *m = btnTools->menu()) {
                for (QAction *act : m->actions()) {
                    const QString tag = act->data().toString();
                    if (tag == QLatin1String("find_replace"))
                        act->setText(tr("Find / Replace..."));
                    else if (tag == QLatin1String("find"))
                        act->setText(tr("Find..."));
                    else if (tag == QLatin1String("fill_down"))
                        act->setText(tr("Fill Down"));
                    else if (tag == QLatin1String("reimport"))
                        act->setText(tr("Re-import from Source"));
                }
            }
        }
    }
    if (d_btn_quick_col_props) {
        d_btn_quick_col_props->setIcon(
                IconLoader::duotoneIcon(QStringLiteral("settings"), 14, false));
        d_btn_quick_col_props->setIconSize(QSize(14, 14));
        d_btn_quick_col_props->setText(tr("Col Props"));
        d_btn_quick_col_props->setAccessibleName(tr("Col Props"));
        d_btn_quick_col_props->setToolTip(tr("Toggle Column Type & Format Side Panel"));
        if (d_btn_quick_col_props->toolButtonStyle() != Qt::ToolButtonIconOnly) {
            const int needW = qMax(80,
                                   d_btn_quick_col_props->fontMetrics().horizontalAdvance(
                                           d_btn_quick_col_props->text())
                                           + 42);
            d_btn_quick_col_props->setMinimumWidth(needW);
        }
    }
    if (d_quick_bar) {
        if (QToolButton *moreBtn = d_quick_bar->findChild<QToolButton *>(
                    QStringLiteral("WorksheetMoreRoleBtn"))) {
            const QString moreTip = tr("More column plot roles (\xC2\xB1xErr, Z, Label, Disregard)");
            moreBtn->setToolTip(moreTip);
            moreBtn->setAccessibleName(moreTip);
            if (QMenu *m = moreBtn->menu()) {
                for (QAction *act : m->actions()) {
                    const int rc = act->data().toInt();
                    if (rc == QuickRoleYErr)
                        act->setText(tr("\xC2\xB1yErr"));
                    else if (rc == QuickRoleXErr)
                        act->setText(tr("\xC2\xB1xErr"));
                    else if (rc == QuickRoleZ)
                        act->setText(QStringLiteral("Z"));
                    else if (rc == QuickRoleLabel)
                        act->setText(tr("Label"));
                    else if (rc == QuickRoleNone)
                        act->setText(tr("Disregard"));
                }
            }
        }
    }
    syncQuickBarState();

    // prevent losing current selection on retranslate
    auto index = ui.type_box->currentIndex();
    if (-1 == index)
        index = 0;
    ui.type_box->clear();
    ui.type_box->addItem(d_origin_pro_style ? tr("Text & Numeric") : tr("Numeric"),
                         QVariant(int(SciDAVis::ColumnMode::Numeric)));
    ui.type_box->addItem(tr("Text"), QVariant(int(SciDAVis::ColumnMode::Text)));
    ui.type_box->addItem(tr("Month names"), QVariant(int(SciDAVis::ColumnMode::Month)));
    ui.type_box->addItem(tr("Day names"), QVariant(int(SciDAVis::ColumnMode::Day)));
    ui.type_box->addItem(tr("Date and time"), QVariant(int(SciDAVis::ColumnMode::DateTime)));
    ui.type_box->setCurrentIndex(index);

    // prevent losing current selection on retranslate
    index = ui.date_time_interval->currentIndex();
    if (-1 == index)
        index = 0;
    ui.date_time_interval->clear();
    ui.date_time_interval->addItem(tr("years"), int(NumericDateTimeBaseFilter::UnitInterval::Year));
    ui.date_time_interval->addItem(tr("months"),
                                   int(NumericDateTimeBaseFilter::UnitInterval::Month));
    ui.date_time_interval->addItem(tr("days"), int(NumericDateTimeBaseFilter::UnitInterval::Day));
    ui.date_time_interval->addItem(tr("hours"), int(NumericDateTimeBaseFilter::UnitInterval::Hour));
    ui.date_time_interval->addItem(tr("minutes"),
                                   int(NumericDateTimeBaseFilter::UnitInterval::Minute));
    ui.date_time_interval->addItem(tr("seconds"),
                                   int(NumericDateTimeBaseFilter::UnitInterval::Second));
    ui.date_time_interval->addItem(tr("milliseconds"),
                                   int(NumericDateTimeBaseFilter::UnitInterval::Millisecond));
    ui.date_time_interval->setCurrentIndex(index);

    if (d_table)
        d_table->retranslateStrings();

    // TODO: implement formula stuff
    // ui.formula_info->document()->setPlainText("not implemented yet");
}

void TableView::advanceCell()
{
    if (d_table) {
        QModelIndex idx = d_view_widget->currentIndex();
        if (idx.row() + 1 >= d_table->rowCount()) {
            int new_size = d_table->rowCount() + 1;
            d_table->setRowCount(new_size);
        }
        d_view_widget->setCurrentIndex(idx.sibling(idx.row() + 1, idx.column()));
    }
}

void TableView::goToCell(int row, int col)
{
    QModelIndex index = d_model->index(row, col);
    d_view_widget->scrollTo(index);
    d_view_widget->setCurrentIndex(index);
}

void TableView::selectAll()
{
    d_view_widget->selectAll();
}

void TableView::deselectAll()
{
    d_view_widget->clearSelection();
}

void TableView::toggleControlTabBar()
{
    d_control_tabs->setVisible(!d_control_tabs->isVisible());
    if (d_control_tabs->isVisible())
        d_hide_button->setArrowType(Qt::RightArrow);
    else
        d_hide_button->setArrowType(Qt::LeftArrow);
    syncQuickBarState();
}

void TableView::handleHorizontalSectionMoved(int, int from, int to)
{
    static bool inside = false;
    if (inside)
        return;

    inside = true;
    d_view_widget->horizontalHeader()->moveSection(to, from);
    inside = false;
    if (d_table)
        d_table->moveColumn(from, to);
}

void TableView::handleHorizontalHeaderDoubleClicked(int index)
{
    if (d_table && index >= 0 && index < d_table->columnCount()) {
        d_table->setCurrentColumn(index);
        emit d_table->requestColumnPropertiesDialog(index);
        return;
    }
    showControlDescriptionTab();
}

bool TableView::areCommentsShown() const
{
    return d_horizontal_header->areCommentsShown();
}

void TableView::toggleComments()
{
    const bool next = !areCommentsShown();
    d_user_hid_comments = !next;
    showComments(next);
}

void TableView::showComments(bool on)
{
    d_horizontal_header->showComments(on);
    updateCornerLabelsMinWidth();
    if (d_corner_btn)
        d_corner_btn->update();
    if (d_origin_sheet_prev_btn) {
        d_origin_sheet_prev_btn->setToolTip(tr("Previous Sheet"));
        d_origin_sheet_prev_btn->setAccessibleName(tr("Previous Sheet"));
    }
    if (d_origin_sheet_next_btn) {
        d_origin_sheet_next_btn->setToolTip(tr("Next Sheet"));
        d_origin_sheet_next_btn->setAccessibleName(tr("Next Sheet"));
    }
    if (d_origin_sheet_add_btn) {
        d_origin_sheet_add_btn->setToolTip(tr("Add New Sheet"));
        d_origin_sheet_add_btn->setAccessibleName(tr("Add New Sheet"));
    }
    syncOriginWorksheetTabBar();
    update();
}

void TableView::currentColumnChanged(const QModelIndex &current, const QModelIndex &previous)
{
    int col = current.column();
    if (col < 0 || (d_table && col >= d_table->columnCount()))
        return;
    if (col != previous.column())
        d_quick_fx_dirty = false;
    setColumnForControlTabs(col);
    d_table->setCurrentColumn(col);
}

void TableView::setColumnForControlTabs(int col)
{
    if (d_table) {
        if (col < 0 || col >= d_table->columnCount())
            return;
        ScopedUiFlagGuard guard(d_updating_ui);
        d_comment_dirty = false;
        Column *col_ptr = d_table->column(col);

        QString str =
                tr("Current column:\nName: %1\nPosition: %2").arg(col_ptr->name()).arg(col + 1);

        QSignalBlocker bName(ui.name_edit);
        ui.name_edit->setText(col_ptr->name());
        if (d_long_name_edit) {
            QSignalBlocker bLn(d_long_name_edit);
            d_long_name_edit->setText(col_ptr->longName());
        }
        if (d_units_edit) {
            QSignalBlocker bUn(d_units_edit);
            d_units_edit->setText(col_ptr->units());
        }
        if (ui.comment_box) {
            QSignalBlocker bCmt(ui.comment_box);
            ui.comment_box->document()->setPlainText(col_ptr->comment());
        }
        ui.type_box->setCurrentIndex(ui.type_box->findData((int)col_ptr->columnMode()));
        switch (col_ptr->columnMode()) {
        case SciDAVis::ColumnMode::Numeric: {
            Double2StringFilter *filter =
                    static_cast<Double2StringFilter *>(col_ptr->outputFilter());
            QString fmtKey = QStringLiteral("sig");
            if (filter->isDefaultFormat())
                fmtKey = QStringLiteral("default");
            else if (filter->isEngineeringNotation())
                fmtKey = QStringLiteral("eng");
            else {
                switch (filter->numericFormat()) {
                case 'f':
                    fmtKey = QStringLiteral("decimal");
                    break;
                case 'e':
                    fmtKey = QStringLiteral("sci_e");
                    break;
                case 'E':
                    fmtKey = QStringLiteral("sci_E");
                    break;
                case 'G':
                    fmtKey = QStringLiteral("auto_E");
                    break;
                case 'g':
                default:
                    fmtKey = QStringLiteral("sig");
                    break;
                }
            }
            const int fmtIdx = ui.format_box->findData(fmtKey);
            ui.format_box->setCurrentIndex(fmtIdx >= 0 ? fmtIdx : 0);
            QSignalBlocker bDig(ui.digits_box);
            ui.digits_box->setValue(filter->numDigits());
            QSignalBlocker bTh(ui.thousands_check);
            ui.thousands_check->setChecked(filter->thousandsSeparator());
            ui.thousands_check->setEnabled(true);
            ui.thousands_check->setVisible(true);
            ui.date_time_interval->setVisible(false);
            ui.date_time_interval_label->setVisible(false);
            ui.date_time_0->setVisible(false);
            ui.date_time_0_label->setVisible(false);
            break;
        }
        case SciDAVis::ColumnMode::Month:
        case SciDAVis::ColumnMode::Day:
        case SciDAVis::ColumnMode::DateTime: {
            DateTime2StringFilter *filter =
                    static_cast<DateTime2StringFilter *>(col_ptr->outputFilter());
            QSignalBlocker bFmt(ui.formatLineEdit);
            ui.formatLineEdit->setText(filter->format());
            ui.format_box->setCurrentIndex(ui.format_box->findData(filter->format()));
            auto num_filter = col_ptr->numericDateTimeBaseFilter();
            if (num_filter) { // Month/Day columns used to have none
                ui.date_time_0->setDateTime(num_filter->getBaseDateTime());
                auto unit = static_cast<int>(num_filter->getUnitInterval());
                ui.date_time_interval->setCurrentIndex(ui.date_time_interval->findData(unit));
            }
            break;
        }
        default:
            ui.date_time_interval->setVisible(false);
            ui.date_time_interval_label->setVisible(false);
            ui.date_time_0->setVisible(false);
            ui.date_time_0_label->setVisible(false);
            break;
        }
        QString fxStr;
        const QList<Interval<int>> ivs = col_ptr->formulaIntervals();
        for (const Interval<int> &iv : ivs) {
            const QString f = col_ptr->formula(iv.start()).trimmed();
            if (!f.isEmpty()) {
                fxStr = f;
                break;
            }
        }
        if (fxStr.isEmpty())
            fxStr = col_ptr->formula(0);
        ui.formula_box->setPlainText(fxStr);
        syncQuickBarState();
    }
}

void TableView::handleAspectDescriptionChanged(const AbstractAspect *aspect)
{
    if (d_table) {
        if (aspect == static_cast<const AbstractAspect *>(d_table)) {
            syncOriginWorksheetTabBar();
            return;
        }
        const Column *col = qobject_cast<const Column *>(aspect);
        if (!col || col->parentAspect() != static_cast<AbstractAspect *>(d_table))
            return;
        const int colIdx = d_table->columnIndex(col);
        ui.add_reference_combobox->setItemText(colIdx, "col(\"" + col->name() + "\")");
        if (!areCommentsShown() && !d_user_hid_comments) {
            if (!col->longName().isEmpty() || !col->units().isEmpty()
                || !col->comment().isEmpty() || !col->formulaIntervals().isEmpty()) {
                showComments(true);
            }
        }
        autoExpandColumnWidthForHeader(colIdx, false);
        // Both the header relayout and the quick bar (which scans the selection of every
        // column) cost O(columns); run them once after a burst of per-column changes
        // instead of once per column.
        if (d_horizontal_header)
            d_horizontal_header->scheduleRefresh();
        if (!d_updating_ui && d_view_widget && d_view_widget->selectionModel()) {
            const int curCol = d_view_widget->selectionModel()->currentIndex().column();
            if (curCol == colIdx)
                setColumnForControlTabs(curCol);
            else
                scheduleQuickBarSync();
        }
    }
}

void TableView::scheduleQuickBarSync()
{
    if (d_quick_bar_sync_pending)
        return;
    d_quick_bar_sync_pending = true;
    QTimer::singleShot(0, this, [this]() {
        if (!d_quick_bar_sync_pending)
            return;
        d_quick_bar_sync_pending = false;
        if (!d_updating_ui)
            syncQuickBarState();
    });
}

void TableView::handleAspectAdded(const AbstractAspect *aspect)
{
    if (d_table) {
        const Column *col = qobject_cast<const Column *>(aspect);
        if (!col || col->parentAspect() != static_cast<AbstractAspect *>(d_table))
            return;
        const int colIdx = d_table->indexOfChild(aspect);
        ui.add_reference_combobox->insertItem(colIdx, "col(\"" + col->name() + "\")");
        autoExpandColumnWidthForHeader(colIdx, false);
    }
}

void TableView::handleAspectAboutToBeRemoved(const AbstractAspect *parent, int index)
{
    if (parent != d_table)
        return;
    if (d_table) {
        if (const Column *col = d_table->column(index)) {
            d_saved_pre_origin_col_widths.remove(col);
            d_origin_manual_resized_cols.remove(col);
        }
    }
    ui.add_reference_combobox->removeItem(index);
}

void TableView::selectionChanged(const QItemSelection &selected, const QItemSelection &deselected)
{
    Q_UNUSED(selected);
    Q_UNUSED(deselected);
    syncQuickBarState();
    updateSelectionStats();
}

void TableView::updateSelectionStats()
{
    auto emitIfChanged = [this](const QString &summary) {
        if (summary != d_last_selection_stats) {
            d_last_selection_stats = summary;
            emit selectionStatsChanged(summary);
        }
    };
    auto emitDetailedIfChanged = [this](int count, double mean, double sum, double sd,
                                        const QString &coordText) {
        if (count != d_last_stats_count || coordText != d_last_stats_coord
            || (count > 0
                && (mean != d_last_stats_mean || sum != d_last_stats_sum || sd != d_last_stats_sd))) {
            d_last_stats_count = count;
            d_last_stats_mean = mean;
            d_last_stats_sum = sum;
            d_last_stats_sd = sd;
            d_last_stats_coord = coordText;
            emit worksheetSelectionStatsDetailed(count, mean, sum, sd, coordText);
        }
    };

    if (!d_table || !d_view_widget || !d_view_widget->selectionModel()) {
        emitIfChanged(QString());
        emitDetailedIfChanged(0, 0.0, 0.0, 0.0, QString());
        return;
    }
    const QItemSelection sel = d_view_widget->selectionModel()->selection();
    if (sel.isEmpty()) {
        emitIfChanged(QString());
        emitDetailedIfChanged(0, 0.0, 0.0, 0.0, QString());
        return;
    }

    const int nCols = d_table->columnCount();
    const int nRows = d_table->rowCount();
    QMap<int, QVector<Interval<int>>> colRanges;
    int minRow = nRows;
    int maxRow = -1;
    int minCol = nCols;
    int maxCol = -1;
    for (const QItemSelectionRange &rng : sel) {
        if (!rng.isValid())
            continue;
        const int c0 = qMax(0, rng.left());
        const int c1 = qMin(nCols - 1, rng.right());
        const int r0 = qMax(0, rng.top());
        const int r1 = qMin(nRows - 1, rng.bottom());
        if (c0 > c1 || r0 > r1)
            continue;
        minCol = qMin(minCol, c0);
        maxCol = qMax(maxCol, c1);
        minRow = qMin(minRow, r0);
        maxRow = qMax(maxRow, r1);
        for (int c = c0; c <= c1; ++c)
            colRanges[c].append(Interval<int>(r0, r1));
    }

    if (colRanges.isEmpty()) {
        emitIfChanged(QString());
        emitDetailedIfChanged(0, 0.0, 0.0, 0.0, QString());
        return;
    }

    int selectedCells = 0;
    for (auto it = colRanges.begin(); it != colRanges.end(); ++it) {
        QVector<Interval<int>> &ivs = it.value();
        std::sort(ivs.begin(), ivs.end(), [](const Interval<int> &a, const Interval<int> &b) {
            return a.start() < b.start();
        });
        QVector<Interval<int>> merged;
        merged.reserve(ivs.size());
        for (const Interval<int> &iv : ivs) {
            if (!merged.isEmpty() && iv.start() <= merged.last().end() + 1)
                merged.last().setEnd(qMax(merged.last().end(), iv.end()));
            else
                merged.append(iv);
        }
        ivs = merged;
        for (const Interval<int> &iv : ivs)
            selectedCells += iv.size();
    }

    QString coordText;
    if (minRow <= maxRow && minCol <= maxCol) {
        const QString tblName = d_table->name();
        const Column *c0Ptr = (minCol >= 0 && minCol < nCols) ? d_table->column(minCol) : nullptr;
        const Column *c1Ptr = (maxCol >= 0 && maxCol < nCols) ? d_table->column(maxCol) : nullptr;
        const QString c0Name = c0Ptr ? c0Ptr->name() : QString::number(minCol + 1);
        const QString c1Name = c1Ptr ? c1Ptr->name() : QString::number(maxCol + 1);
        if (minRow == maxRow && minCol == maxCol) {
            coordText = QStringLiteral("[%1]!%2[%3]")
                                .arg(tblName)
                                .arg(minRow + 1)
                                .arg(c0Name);
        } else if (minCol == maxCol) {
            coordText = QStringLiteral("[%1]!%2..%3[%4]")
                                .arg(tblName)
                                .arg(minRow + 1)
                                .arg(maxRow + 1)
                                .arg(c0Name);
        } else {
            coordText = QStringLiteral("[%1]!%2..%3[%4..%5]")
                                .arg(tblName)
                                .arg(minRow + 1)
                                .arg(maxRow + 1)
                                .arg(c0Name, c1Name);
        }
    }

    int count = 0;
    double mean = 0.0;
    double sum = 0.0;
    double m2 = 0.0;
    for (auto it = colRanges.constBegin(); it != colRanges.constEnd(); ++it) {
        const Column *colPtr = d_table->column(it.key());
        if (!colPtr || colPtr->columnMode() != SciDAVis::ColumnMode::Numeric)
            continue;
        const int maxColRow = colPtr->rowCount() - 1;
        if (maxColRow < 0)
            continue;
        for (const Interval<int> &iv : it.value()) {
            const int rStart = iv.start();
            const int rEnd = qMin(iv.end(), maxColRow);
            for (int r = rStart; r <= rEnd; ++r) {
                if (colPtr->isInvalid(r) || colPtr->isMasked(r))
                    continue;
                const double v = colPtr->valueAt(r);
                if (!std::isfinite(v))
                    continue;
                ++count;
                sum += v;
                const double delta = v - mean;
                mean += delta / count;
                m2 += delta * (v - mean);
            }
        }
    }

    const double sd = (count >= 2) ? std::sqrt(qMax(0.0, m2 / (count - 1))) : 0.0;
    emitDetailedIfChanged(count, mean, sum, sd, coordText);

    if (selectedCells < 2 || count == 0) {
        emitIfChanged(QString());
        return;
    }
    const QLocale loc;
    if (count == 1) {
        emitIfChanged(tr("N = 1  |  Mean = %1  |  SD = --").arg(loc.toString(mean, 'g', 5)));
        return;
    }
    emitIfChanged(tr("N = %1  |  Mean = %2  |  SD = %3")
                          .arg(count)
                          .arg(loc.toString(mean, 'g', Fit::digitsForError(mean, sd, 5)),
                               loc.toString(sd, 'g', 5)));
}

void TableView::updateFormatBox()
{
    ScopedUiFlagGuard guard(d_updating_ui);
    int type_index = ui.type_box->currentIndex();
    if (type_index < 0)
        return; // should never happen
    ui.format_box->clear();
    ui.digits_box->setEnabled(false);
    ui.thousands_check->setEnabled(false);
    ui.formatLineEdit->setEnabled(false);
    ui.date_time_interval->setEnabled(false);
    ui.date_time_0->setEnabled(false);
    switch (static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt())) {
    case SciDAVis::ColumnMode::Numeric:
        ui.digits_box->setEnabled(true);
        ui.thousands_check->setEnabled(true);
        ui.format_box->addItem(tr("Default"), QStringLiteral("default"));
        ui.format_box->addItem(tr("Decimal Places (n)"), QStringLiteral("decimal"));
        ui.format_box->addItem(tr("Significant Digits (n)"), QStringLiteral("sig"));
        ui.format_box->addItem(tr("Scientific (e)"), QStringLiteral("sci_e"));
        ui.format_box->addItem(tr("Scientific (E)"), QStringLiteral("sci_E"));
        ui.format_box->addItem(tr("Engineering (k)"), QStringLiteral("eng"));
        ui.format_box->addItem(tr("Automatic (E)"), QStringLiteral("auto_E"));
        break;
    case SciDAVis::ColumnMode::Text:
        ui.format_box->addItem(tr("Text"), QVariant());
        break;
    case SciDAVis::ColumnMode::Month:
        ui.format_box->addItem(tr("Number without leading zero"), QVariant("M"));
        ui.format_box->addItem(tr("Number with leading zero"), QVariant("MM"));
        ui.format_box->addItem(tr("Abbreviated month name"), QVariant("MMM"));
        ui.format_box->addItem(tr("Full month name"), QVariant("MMMM"));
        break;
    case SciDAVis::ColumnMode::Day:
        ui.format_box->addItem(tr("Number without leading zero"), QVariant("d"));
        ui.format_box->addItem(tr("Number with leading zero"), QVariant("dd"));
        ui.format_box->addItem(tr("Abbreviated day name"), QVariant("ddd"));
        ui.format_box->addItem(tr("Full day name"), QVariant("dddd"));
        break;
    case SciDAVis::ColumnMode::DateTime: {
        // TODO: allow adding of the combo box entries here
        const char *date_strings[] = {
            "yyyy-MM-dd", "yyyy/MM/dd", "dd/MM/yyyy", "dd/MM/yy", "dd.MM.yyyy",
            "dd.MM.yy",   "MM/yyyy",    "dd.MM.",     "yyyyMMdd", 0
        };

        const char *time_strings[] = {
            "hh",           "hh ap",        "hh:mm",     "hh:mm ap", "hh:mm:ss",
            "hh:mm:ss.zzz", "hh:mm:ss:zzz", "mm:ss.zzz", "hhmmss",   0
        };
        int j, i;
        for (i = 0; date_strings[i] != 0; i++)
            ui.format_box->addItem(QString(date_strings[i]), QVariant(date_strings[i]));
        for (j = 0; time_strings[j] != 0; j++)
            ui.format_box->addItem(QString(time_strings[j]), QVariant(time_strings[j]));
        for (i = 0; date_strings[i] != 0; i++)
            for (j = 0; time_strings[j] != 0; j++)
                ui.format_box->addItem(
                        QString("%1 %2").arg(date_strings[i]).arg(time_strings[j]),
                        QVariant(QString(date_strings[i]) + " " + QString(time_strings[j])));
        ui.formatLineEdit->setEnabled(true);
        ui.date_time_interval->setEnabled(true);
        ui.date_time_0->setEnabled(true);
        break;
    }
    default:
        ui.format_box->addItem(QString()); // just for savety to have at least one item in any case
    }
    ui.format_box->setCurrentIndex(0);
    ui.digits_box->setVisible(ui.digits_box->isEnabled());
    ui.digits_label->setVisible(ui.digits_box->isEnabled());
    ui.thousands_check->setVisible(ui.thousands_check->isEnabled());
    ui.formatLineEdit->setVisible(ui.formatLineEdit->isEnabled());
    ui.format_label2->setVisible(ui.formatLineEdit->isEnabled());
    if (ui.format_label2->isVisible())
        ui.format_label->setText(tr("Predefined:"));
    else
        ui.format_label->setText(tr("Format:"));
    ui.date_time_interval->setVisible(ui.date_time_interval->isEnabled());
    ui.date_time_interval_label->setVisible(ui.date_time_interval->isEnabled());
    ui.date_time_0->setVisible(ui.date_time_0->isEnabled());
    ui.date_time_0_label->setVisible(ui.date_time_0->isEnabled());
}

void TableView::updateTypeInfo()
{
    int format_index = ui.format_box->currentIndex();
    int type_index = ui.type_box->currentIndex();

    QString str = tr("Selected column type:\n");
    if (format_index >= 0 && type_index >= 0) {
        SciDAVis::ColumnMode type = static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt());
        switch (type) {
        case SciDAVis::ColumnMode::Numeric: {
            str += tr("Double precision\nfloating point values\n");
            const QString fmtKey = ui.format_box->itemData(format_index).toString();
            const bool isDef = (fmtKey == QLatin1String("default"));
            const bool isSig = (fmtKey == QLatin1String("sig")
                                || fmtKey == QLatin1String("auto_E"));
            ui.digits_box->setMinimum(isSig ? 1 : 0);
            ui.digits_box->setEnabled(!isDef);
            ui.thousands_check->setEnabled(true);
            ui.digits_label->setText(isSig ? tr("Significant Digits:")
                                           : (isDef ? tr("Digits:") : tr("Decimal Places:")));
            break;
        }
        case SciDAVis::ColumnMode::Text:
            str += tr("Text\n");
            break;
        case SciDAVis::ColumnMode::Month:
            str += tr("Month names\n");
            break;
        case SciDAVis::ColumnMode::Day:
            str += tr("Days of the week\n");
            break;
        case SciDAVis::ColumnMode::DateTime:
            str += tr("Dates and/or times\n");
            ui.formatLineEdit->setEnabled(true);
            break;
        }
        str += tr("Example: ");
        switch (type) {
        case SciDAVis::ColumnMode::Numeric: {
            const QString fmtKey = ui.format_box->itemData(format_index).toString();
            char fmtChar = 'g';
            bool isDef = false;
            bool isEng = false;
            if (fmtKey == QLatin1String("default")) {
                fmtChar = 'g';
                isDef = true;
            } else if (fmtKey == QLatin1String("decimal")) {
                fmtChar = 'f';
            } else if (fmtKey == QLatin1String("sci_e")) {
                fmtChar = 'e';
            } else if (fmtKey == QLatin1String("sci_E")) {
                fmtChar = 'E';
            } else if (fmtKey == QLatin1String("eng")) {
                fmtChar = 'e';
                isEng = true;
            } else if (fmtKey == QLatin1String("auto_E")) {
                fmtChar = 'G';
            }
            str += Double2StringFilter::formatDouble(1234.567890123456, fmtChar,
                                                     ui.digits_box->value(), isDef, isEng,
                                                     ui.thousands_check->isChecked());
            break;
        }
        case SciDAVis::ColumnMode::Text:
            str += tr("Hello world!\n");
            break;
        case SciDAVis::ColumnMode::Month:
            str += QLocale().toString(QDate(1900, 1, 1),
                                      ui.format_box->itemData(format_index).toString());
            break;
        case SciDAVis::ColumnMode::Day:
            str += QLocale().toString(QDate(1900, 1, 1),
                                      ui.format_box->itemData(format_index).toString());
            break;
        case SciDAVis::ColumnMode::DateTime:
            ui.formatLineEdit->setText(ui.format_box->itemData(format_index).toString());
            ui.date_time_0->setDisplayFormat(ui.format_box->itemData(format_index).toString());
            str += QDateTime(QDate(1900, 1, 1), QTime(23, 59, 59, 999))
                           .toString(ui.formatLineEdit->text());
            break;
        }
    } else if (format_index == -1 && type_index >= 0
               && static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt())
                       == SciDAVis::ColumnMode::DateTime) {
        str += tr("Dates and/or times\n");
        ui.formatLineEdit->setEnabled(true);
        str += tr("Example: ");
        str += QDateTime(QDate(1900, 1, 1), QTime(23, 59, 59, 999))
                       .toString(ui.formatLineEdit->text());
    }

    ui.type_info->setText(str);
    const bool isNumericType = type_index >= 0
            && static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt())
                    == SciDAVis::ColumnMode::Numeric;
    ui.digits_box->setVisible(isNumericType);
    ui.digits_label->setVisible(isNumericType);
    ui.thousands_check->setVisible(isNumericType);
    ui.formatLineEdit->setVisible(ui.formatLineEdit->isEnabled());
    ui.format_label2->setVisible(ui.formatLineEdit->isEnabled());
    if (ui.format_label2->isVisible())
        ui.format_label->setText(tr("Predefined:"));
    else
        ui.format_label->setText(tr("Format:"));
}

void TableView::handleFormatLineEditChange()
{
    int type_index = ui.type_box->currentIndex();

    if (type_index >= 0) {
        SciDAVis::ColumnMode type = static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt());
        if (type == SciDAVis::ColumnMode::DateTime) {
            QString str = tr("Selected column type:\n");
            str += tr("Dates and/or times\n");
            str += tr("Example: ");
            str += QDateTime(QDate(1900, 1, 1), QTime(23, 59, 59, 999))
                           .toString(ui.formatLineEdit->text());
            ui.type_info->setText(str);
            ui.date_time_0->setDisplayFormat(ui.formatLineEdit->text());
        }
    }
}

void TableView::showControlDescriptionTab()
{
    if (d_table && d_table->columnCount() > 0) {
        int col = -1;
        if (d_view_widget && d_view_widget->selectionModel())
            col = d_view_widget->selectionModel()->currentIndex().column();
        if (col < 0 || col >= d_table->columnCount())
            col = firstSelectedColumn(false);
        if (col < 0 || col >= d_table->columnCount())
            col = 0;
        d_table->setCurrentColumn(col);
        emit d_table->requestColumnPropertiesDialog(col);
        return;
    }
    showControlTypeTab();
}

void TableView::showControlTypeTab()
{
    d_control_tabs->setVisible(true);
    d_hide_button->setArrowType(Qt::RightArrow);
    if (ui.tab_widget && ui.format_tab)
        ui.tab_widget->setCurrentWidget(ui.format_tab);
    ui.tab_widget->setFocus();
    syncQuickBarState();
}

void TableView::showControlFormulaTab()
{
    if (d_origin_pro_style && d_horizontal_header && d_table && d_table->columnCount() > 0) {
        int col = -1;
        if (d_view_widget && d_view_widget->selectionModel())
            col = d_view_widget->selectionModel()->currentIndex().column();
        if (col < 0 || col >= d_table->columnCount())
            col = firstSelectedColumn(false);
        if (col < 0 || col >= d_table->columnCount())
            col = 0;
        d_horizontal_header->beginInlineSubHeaderEdit(col, 3);
        return;
    }
    if (d_edit_quick_fx) {
        if (d_quick_bar && d_quick_bar->isHidden())
            d_quick_bar->show();
        d_edit_quick_fx->setFocus(Qt::ShortcutFocusReason);
        d_edit_quick_fx->selectAll();
        return;
    }
    showControlTypeTab();
}

void TableView::applyDescription()
{
    if (d_updating_ui)
        return;
    ScopedUiFlagGuard guard(d_updating_ui);
    QItemSelectionModel *sel_model = d_view_widget ? d_view_widget->selectionModel() : nullptr;
    if (!sel_model)
        return;
    int index = sel_model->currentIndex().column();
    if (d_table && index >= 0 && index < d_table->columnCount()) {
        Column *col = d_table->column(index);
        if (!col)
            return;
        // changing the name triggers an update of the UI, which also resets the content of the
        // comment box => need to cache it so name and comment can be changed simultaneously
        const QString shortName = ui.name_edit->text().trimmed();
        const QString longName = d_long_name_edit ? d_long_name_edit->text() : QString();
        const QString unitsStr = d_units_edit ? d_units_edit->text() : QString();
        const QString comment = ui.comment_box->document()->toPlainText();
        d_comment_dirty = false;
        if (!shortName.isEmpty() && col->name() != shortName) {
            // In a macro so the formula references rewritten by the rename join its undo step.
            d_table->beginMacro(tr("%1: rename to %2").arg(col->name(), shortName));
            col->setName(shortName);
            d_table->endMacro();
        }
        if (col->longName() != longName)
            col->setLongName(longName);
        if (col->units() != unitsStr)
            col->setUnits(unitsStr);
        if (col->comment() != comment)
            col->setComment(comment);
        if (d_horizontal_header)
            d_horizontal_header->refresh();
    }
}

QString TableView::unreadTextsNotice(const Column *col, const QMap<int, QString> &unread)
{
    if (unread.isEmpty())
        return QString();
    return tr("Column %1: %2 cell(s) could not be read and are empty now (first: row %3, \"%4\").")
            .arg(col->name(), QString::number(unread.size()),
                 QString::number(unread.firstKey() + 1), unread.first().trimmed().left(60));
}

void TableView::showUnreadTexts(QWidget *parent, const QStringList &notices)
{
    if (notices.isEmpty() || ApplicationWindow::isNonInteractiveContext(this))
        return;
    SafeModal::warning(parent, tr("Column type"),
                       notices.mid(0, 10).join(QLatin1Char('\n')) + QLatin1String("\n\n")
                               + tr("Undo (Ctrl+Z) brings the texts back."));
}

void TableView::applyType()
{
    QStringList notices;
    applySelectedType(&notices);
    showUnreadTexts(this, notices);
}

void TableView::applySelectedType(QStringList *notices)
{
    if (d_updating_ui)
        return;
    ScopedUiFlagGuard guard(d_updating_ui);
    int format_index = ui.format_box->currentIndex();
    int type_index = ui.type_box->currentIndex();
    if (type_index < 0 || (format_index < 0 && !ui.formatLineEdit->isEnabled()))
        return;

    SciDAVis::ColumnMode new_mode = (SciDAVis::ColumnMode)ui.type_box->itemData(type_index).toInt();
    QList<Column *> list = selectedColumns();
    if ((0 == list.size()) && (nullptr != d_table->currentColumn()))
        list.append(d_table->currentColumn());
    switch (new_mode) {
    case SciDAVis::ColumnMode::Numeric: {
        const QString fmtKey = ui.format_box->itemData(format_index).toString();
        char fmtChar = 'g';
        bool isDef = false;
        bool isEng = false;
        if (fmtKey == QLatin1String("default")) {
            fmtChar = 'g';
            isDef = true;
        } else if (fmtKey == QLatin1String("decimal")) {
            fmtChar = 'f';
        } else if (fmtKey == QLatin1String("sci_e")) {
            fmtChar = 'e';
        } else if (fmtKey == QLatin1String("sci_E")) {
            fmtChar = 'E';
        } else if (fmtKey == QLatin1String("eng")) {
            fmtChar = 'e';
            isEng = true;
        } else if (fmtKey == QLatin1String("auto_E")) {
            fmtChar = 'G';
        }
        const int digits = isDef ? 6 : ui.digits_box->value();
        const bool thousands = ui.thousands_check->isChecked();
        foreach (Column *col, list) {
            col->beginMacro(QObject::tr("%1: change column type").arg(col->name()));
            future::Table::changeColumnModeKeepingMixed(col, new_mode);
            Double2StringFilter *filter = static_cast<Double2StringFilter *>(col->outputFilter());
            filter->setNumericFormat(fmtChar);
            filter->setNumDigits(digits);
            filter->setDisplayOptions(isDef, isEng, thousands);
            col->endMacro();
        }
        break;
    }
    case SciDAVis::ColumnMode::Text:
        // the texts left in empty numeric cells become the cell text; rows holding a value keep
        // the value (D1-01). The same conversion as the Label role and the RPC (D1-02).
        foreach (Column *col, list)
            future::Table::convertColumnToTextKeepingMixed(col);
        break;
    case SciDAVis::ColumnMode::Month:
    case SciDAVis::ColumnMode::Day:
    case SciDAVis::ColumnMode::DateTime:
        QString format;
        if (ui.formatLineEdit->isEnabled())
            format = ui.formatLineEdit->text();
        else
            format = ui.format_box->itemData(format_index).toString();
        foreach (Column *col, list) {
            col->beginMacro(QObject::tr("%1: change column type").arg(col->name()));
            SciDAVis::ColumnMode old_mode = col->columnMode();
            AbstractFilter *converter = 0;
            switch (old_mode) {
            case SciDAVis::ColumnMode::Numeric: // the mode is changed
            case SciDAVis::ColumnMode::DateTime: // the mode is not changed, but numeric converter parameters is
                                     // (possibly) changed
                if (ui.date_time_interval->isVisible()) {
                    Double2DateTimeFilter::UnitInterval unit =
                            (Double2DateTimeFilter::UnitInterval)ui.date_time_interval
                                    ->itemData(ui.date_time_interval->currentIndex())
                                    .toInt();
                    QDateTime date_time_0 = ui.date_time_0->dateTime();
                    converter = new Double2DateTimeFilter(unit, date_time_0);
                }
                break;
            case SciDAVis::ColumnMode::Text:
                if (new_mode == SciDAVis::ColumnMode::DateTime)
                    converter = new String2DateTimeFilter(format);
                break;
            default:
                break;
            }
            if (d_table)
                d_table->clearMixedCellTextsWithUndo(col);
            const QMap<int, QString> texts = future::Table::textsWithValue(col);
            col->setColumnMode(new_mode, converter);
            const QString notice =
                    unreadTextsNotice(col, future::Table::unreadTexts(col, texts));
            if (!notice.isEmpty())
                notices->append(notice);
            {
                auto filter = dynamic_cast<DateTime2StringFilter *>(col->outputFilter());
                if (nullptr != filter)
                    filter->setFormat(format);
            }
            {
                auto filter = dynamic_cast<String2DateTimeFilter *>(col->inputFilter());
                if (nullptr != filter)
                    filter->setFormat(format);
            }
            col->endMacro();
        }
        break;
    }
}

void TableView::handleHeaderDataChanged(Qt::Orientation orientation, int first, int last)
{
    if (orientation != Qt::Horizontal)
        return;

    QItemSelectionModel *sel_model = d_view_widget->selectionModel();

    int col = sel_model->currentIndex().column();
    if (col < first || col > last)
        return;
    setColumnForControlTabs(col);
}

int TableView::selectedColumnCount(bool full)
{
    int count = 0;
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++)
            if (isColumnSelected(i, full))
                count++;
    }
    return count;
}

int TableView::selectedColumnCount(SciDAVis::PlotDesignation pd)
{
    int count = 0;
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++)
            if (isColumnSelected(i, false) && (d_table->column(i)->plotDesignation() == pd))
                count++;
    }
    return count;
}

bool TableView::isColumnSelected(int col, bool full)
{
    if (full)
        return d_view_widget->selectionModel()->isColumnSelected(col, QModelIndex());
    else
        return d_view_widget->selectionModel()->columnIntersectsSelection(col, QModelIndex());
}

QList<Column *> TableView::selectedColumns(bool full)
{
    QList<Column *> list;
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++)
            if (isColumnSelected(i, full))
                list << d_table->column(i);
    }
    return list;
}

QList<int> TableView::selectedColumnIndices(bool full)
{
    QList<int> list;
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++) {
            if (isColumnSelected(i, full))
                list << i;
        }
    }
    return list;
}

QByteArray TableView::buildColumnMimePayload(future::Table *table, const QList<int> &colIndices,
                                             int anchorCol)
{
    if (!table || table->columnCount() <= 0)
        return QByteArray();

    const int totalCols = table->columnCount();
    QList<int> orderedCols;
    for (int c : colIndices) {
        if (c >= 0 && c < totalCols && !orderedCols.contains(c))
            orderedCols.append(c);
    }
    if (orderedCols.isEmpty() && anchorCol >= 0 && anchorCol < totalCols)
        orderedCols.append(anchorCol);
    if (orderedCols.isEmpty())
        return QByteArray();
    std::sort(orderedCols.begin(), orderedCols.end());

    QList<int> xCols;
    QList<int> errCols;
    QList<int> plotCols;
    for (int c : orderedCols) {
        Column *col = table->column(c);
        if (!col)
            continue;
        const SciDAVis::PlotDesignation pd = col->plotDesignation();
        if (pd == SciDAVis::X)
            xCols.append(c);
        else if (pd == SciDAVis::xErr || pd == SciDAVis::yErr)
            errCols.append(c);
        else
            plotCols.append(c);
    }

    QString xColName;
    QJsonArray xColumnsJson;
    if (!plotCols.isEmpty()) {
        if (xCols.size() == 1) {
            if (Column *xc = table->column(xCols.first()))
                xColName = xc->name();
            for (int k = 0; k < plotCols.size(); ++k)
                xColumnsJson.append(xColName);
        } else {
            for (int k = 0; k < plotCols.size(); ++k) {
                int xi = table->colX(plotCols[k]);
                if (xi < 0 || xi >= totalCols || xi == plotCols[k]) {
                    if (!xCols.isEmpty())
                        xi = xCols.first();
                    else if (totalCols > 1 && plotCols[k] != 0)
                        xi = 0;
                    else if (totalCols > 1)
                        xi = 1;
                    else
                        xi = 0;
                }
                QString curXName;
                if (xi >= 0 && xi < totalCols && table->column(xi))
                    curXName = table->column(xi)->name();
                xColumnsJson.append(curXName);
            }
        }
    } else {
        plotCols = orderedCols;
        errCols.clear();
        for (int k = 0; k < plotCols.size(); ++k) {
            int xi = table->colX(plotCols[k]);
            if (xi == plotCols[k])
                xi = -1;
            if (xi < 0 && totalCols > 1 && plotCols[k] != 0)
                xi = 0;
            QString curXName;
            if (xi >= 0 && xi < totalCols && table->column(xi))
                curXName = table->column(xi)->name();
            xColumnsJson.append(curXName);
            if (k == 0 && plotCols.size() == 1)
                xColName = curXName;
        }
    }

    QJsonArray columnsJson;
    for (int c : plotCols) {
        if (Column *col = table->column(c))
            columnsJson.append(col->name());
    }
    if (columnsJson.isEmpty())
        return QByteArray();

    QJsonArray errColumnsJson;
    for (int c : errCols) {
        if (Column *col = table->column(c))
            errColumnsJson.append(col->name());
    }

    QJsonObject payload;
    payload[QStringLiteral("table")] = table->name();
    payload[QStringLiteral("x_column")] = xColName;
    payload[QStringLiteral("x_columns")] = xColumnsJson;
    payload[QStringLiteral("columns")] = columnsJson;
    payload[QStringLiteral("err_columns")] = errColumnsJson;
    return QJsonDocument(payload).toJson(QJsonDocument::Compact);
}

QByteArray TableView::buildSelectedColumnsMimePayload(int clickedCol)
{
    if (!d_table)
        return QByteArray();
    QList<int> cols = selectedColumnIndices(false);
    if (clickedCol >= 0 && !cols.contains(clickedCol))
        cols = QList<int> { clickedCol };
    return buildColumnMimePayload(d_table, cols, clickedCol);
}

bool TableView::startColumnDrag(const QList<int> &explicitCols, int clickedCol, QWidget *dragSource)
{
    if (!d_table)
        return false;

    const QByteArray payloadBytes = explicitCols.isEmpty()
            ? buildSelectedColumnsMimePayload(clickedCol)
            : buildColumnMimePayload(d_table, explicitCols, clickedCol);
    if (payloadBytes.isEmpty())
        return false;

    QMimeData *mime = new QMimeData();
    mime->setData(QString::fromUtf8(MultiLayer::kColumnMimeType), payloadBytes);

    QDrag *drag = new QDrag(dragSource ? dragSource : this);
    drag->setMimeData(mime);

    const QJsonObject obj = QJsonDocument::fromJson(payloadBytes).object();
    const QJsonArray colsArr = obj.value(QStringLiteral("columns")).toArray();
    if (!colsArr.isEmpty()) {
        QString label = d_table->name() + QStringLiteral(": ") + colsArr.first().toString();
        if (colsArr.size() > 1)
            label += QStringLiteral(" (+%1)").arg(colsArr.size() - 1);
        QFont badgeFont(QStringLiteral("Arial"), 9, QFont::DemiBold);
        QFontMetrics fm(badgeFont);
        const int padX = 10;
        const int padY = 5;
        const QSize badgeSize(qBound(64, fm.horizontalAdvance(label) + padX * 2, 280),
                              fm.height() + padY * 2);
        QPixmap badge(badgeSize);
        badge.fill(Qt::transparent);
        QPainter p(&badge);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(QColor(30, 64, 175, 230));
        p.setPen(QPen(QColor(191, 219, 254), 1));
        p.drawRoundedRect(badge.rect().adjusted(0, 0, -1, -1), 5.0, 5.0);
        p.setFont(badgeFont);
        p.setPen(Qt::white);
        p.drawText(badge.rect().adjusted(padX, 0, -padX, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   fm.elidedText(label, Qt::ElideRight, badgeSize.width() - padX * 2));
        p.end();
        drag->setPixmap(badge);
        drag->setHotSpot(QPoint(12, badgeSize.height() / 2));
    }

    drag->exec(Qt::CopyAction);
    return true;
}

bool TableView::isPointOnSelectionEdge(const QPoint &viewportPos)
{
    if (!d_table || !d_view_widget || !d_view_widget->viewport() || selectedColumnCount(false) <= 0)
        return false;

    const int c1 = firstSelectedColumn(false);
    const int c2 = lastSelectedColumn(false);
    const int r1 = firstSelectedRow(false);
    const int r2 = lastSelectedRow(false);
    if (c1 < 0 || c2 < c1 || r1 < 0 || r2 < r1)
        return false;

    const QRect vpRect = d_view_widget->viewport()->rect();
    const int left = d_view_widget->columnViewportPosition(c1);
    const int right = d_view_widget->columnViewportPosition(c2) + d_view_widget->columnWidth(c2) - 1;
    const int top = d_view_widget->rowViewportPosition(r1);
    const int bottom = d_view_widget->rowViewportPosition(r2) + d_view_widget->rowHeight(r2) - 1;
    if (right < 0 || left > vpRect.right() || bottom < 0 || top > vpRect.bottom())
        return false;

    const QRect selRect(QPoint(left, top), QPoint(right, bottom));
    const QRect outer = selRect.adjusted(-3, -3, 3, 3);
    const QRect inner = selRect.adjusted(5, 5, -5, -5);
    if (!outer.contains(viewportPos))
        return false;
    if (inner.isValid() && inner.contains(viewportPos))
        return false;
    return true;
}

int TableView::selectedRowCount(bool full)
{
    int count = 0;
    if (d_table) {
        int rows = d_table->rowCount();
        for (int i = 0; i < rows; i++)
            if (isRowSelected(i, full))
                count++;
    }
    return count;
}

bool TableView::isRowSelected(int row, bool full)
{
    if (full)
        return d_view_widget->selectionModel()->isRowSelected(row, QModelIndex());
    else
        return d_view_widget->selectionModel()->rowIntersectsSelection(row, QModelIndex());
}

int TableView::firstSelectedColumn(bool full)
{
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++) {
            if (isColumnSelected(i, full))
                return i;
        }
    }
    return -1;
}

int TableView::lastSelectedColumn(bool full)
{
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = cols - 1; i >= 0; i--)
            if (isColumnSelected(i, full))
                return i;
    }
    return -2;
}

int TableView::firstSelectedRow(bool full)
{
    if (d_table) {
        int rows = d_table->rowCount();
        for (int i = 0; i < rows; i++) {
            if (isRowSelected(i, full))
                return i;
        }
    }
    return -1;
}

int TableView::lastSelectedRow(bool full)
{
    if (d_table) {
        int rows = d_table->rowCount();
        for (int i = rows - 1; i >= 0; i--)
            if (isRowSelected(i, full))
                return i;
    }
    return -2;
}

IntervalAttribute<bool> TableView::selectedRows(bool full)
{
    IntervalAttribute<bool> result;
    if (d_table) {
        int rows = d_table->rowCount();
        for (int i = 0; i < rows; i++)
            if (isRowSelected(i, full))
                result.setValue(i, true);
    }
    return result;
}

bool TableView::hasMultiSelection()
{
    QModelIndexList indexes = d_view_widget->selectionModel()->selectedIndexes();
    if (indexes.size() < 2)
        return false;

    QModelIndex index;
    int minrow = indexes.at(0).row();
    int maxrow = minrow;
    int mincol = indexes.at(0).column();
    int maxcol = mincol;
    foreach (index, indexes) {
        minrow = std::min(minrow, index.row());
        maxrow = std::max(maxrow, index.row());
        mincol = std::min(mincol, index.column());
        maxcol = std::max(maxcol, index.column());
    }
    int spanned = (maxrow - minrow + 1) * (maxcol - mincol + 1);
    return (spanned > d_view_widget->selectionModel()->selectedIndexes().size());
}

bool TableView::isCellSelected(int row, int col)
{
    if (!d_table || row < 0 || col < 0 || row >= d_table->rowCount()
        || col >= d_table->columnCount())
        return false;

    return d_view_widget->selectionModel()->isSelected(d_model->index(row, col));
}

void TableView::setCellSelected(int row, int col, bool select)
{
    d_view_widget->selectionModel()->select(d_model->index(row, col),
                                            select ? QItemSelectionModel::Select
                                                   : QItemSelectionModel::Deselect);
}

void TableView::setCellsSelected(int first_row, int first_col, int last_row, int last_col,
                                 bool select)
{
    QModelIndex top_left = d_model->index(first_row, first_col);
    QModelIndex bottom_right = d_model->index(last_row, last_col);
    d_view_widget->selectionModel()->select(QItemSelection(top_left, bottom_right),
                                            select ? QItemSelectionModel::SelectCurrent
                                                   : QItemSelectionModel::Deselect);
}

void TableView::getCurrentCell(int *row, int *col)
{
    QModelIndex index = d_view_widget->selectionModel()->currentIndex();
    if (index.isValid()) {
        *row = index.row();
        *col = index.column();
    } else {
        *row = -1;
        *col = -1;
    }
}

bool TableView::eventFilter(QObject *watched, QEvent *event)
{
    if (d_corner_btn && watched == d_corner_btn && event && event->type() == QEvent::Paint) {
        QPainter p(d_corner_btn);
        const QRect r = d_corner_btn->rect();
        if (d_origin_pro_style) {
            p.fillRect(r, QColor(0xE2, 0xE5, 0xEC));
            p.setPen(QColor(0xB0, 0xB6, 0xC2));
            p.drawLine(r.topLeft(), r.topRight());
            p.drawLine(r.topRight(), r.bottomRight());
            p.drawLine(r.bottomLeft(), r.bottomRight());
        } else {
            p.fillRect(r, QColor(0xF1, 0xF5, 0xF9));
            p.setPen(QColor(0xCB, 0xD5, 0xE1));
            p.drawLine(r.topRight(), r.bottomRight());
            p.drawLine(r.bottomLeft(), r.bottomRight());
        }
        if (d_horizontal_header && d_horizontal_header->areCommentsShown()) {
            const int topH = d_horizontal_header->topHeaderHeight();
            const int lineH = d_horizontal_header->subRowLineHeight();
            const int nRows = d_horizontal_header->subRowCount();
            p.setPen(d_origin_pro_style ? QColor(0xB0, 0xB6, 0xC2) : QColor(0xCB, 0xD5, 0xE1));
            p.drawLine(r.left(), topH - 1, r.right(), topH - 1);
            const QString labels[4] = {
                originLongNameHeaderLabel(),
                TableCommentsHeaderView::tr("Units"),
                TableCommentsHeaderView::tr("Comments"),
                QStringLiteral("F(x)=")
            };
            QFont f = d_horizontal_header->font();
            const int maxRows = qMin(4, nRows);
            for (int row = 0; row < maxRows; ++row) {
                const int rowTop = topH + 2 + row * lineH;
                if (rowTop >= r.bottom())
                    break;
                const QRect rowRect(r.left(), rowTop, r.width() - 1, lineH);
                if (row < maxRows - 1 && rowRect.bottom() < r.bottom()) {
                    p.setPen(d_origin_pro_style ? QColor(0xB0, 0xB6, 0xC2)
                                                : QColor(0xE2, 0xE8, 0xF0));
                    p.drawLine(r.left() + 1, rowRect.bottom(), r.right() - 1, rowRect.bottom());
                }
                QFont rf = f;
                if (row == 3)
                    rf.setWeight(QFont::DemiBold);
                p.setFont(rf);
                if (d_origin_pro_style)
                    p.setPen(row == 3 ? QColor(0x16, 0x65, 0x34) : QColor(0x1E, 0x29, 0x3B));
                else
                    p.setPen(row == 3 ? QColor(0x1D, 0x4E, 0xD8) : QColor(0x47, 0x55, 0x69));
                const QRect txtRect = rowRect.adjusted(5, 0, -5, 0);
                if (txtRect.width() > 4) {
                    const QFontMetrics fm(rf);
                    p.drawText(txtRect, Qt::AlignLeft | Qt::AlignVCenter,
                               fm.elidedText(labels[row], Qt::ElideRight, txtRect.width()));
                }
            }
        }
        return true;
    }

    if (d_origin_pro_style && event && watched) {
        const QString wName = watched->objectName();
        if ((wName == QLatin1String("ToriEmptyTableHintLabel")
             || wName == QLatin1String("ToriEmptyTableActions")
             || wName == QLatin1String("ToriPlotThisDataBar"))
            && event->type() == QEvent::Show) {
            if (QWidget *w = qobject_cast<QWidget *>(watched)) {
                w->setProperty("_tg_hidden_by_origin_style", true);
                w->hide();
                return true;
            }
        }
    }

    if (d_edit_quick_fx && watched == d_edit_quick_fx && event && event->type() == QEvent::KeyPress) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Escape) {
            cancelQuickFormula();
            return true;
        }
    }

    if (event && event->type() == QEvent::FocusIn
        && (watched == d_long_name_edit || watched == d_units_edit || watched == ui.comment_box)) {
        d_last_desc_edit = qobject_cast<QWidget *>(watched);
    }
    if (ui.comment_box && watched == ui.comment_box && event->type() == QEvent::FocusOut) {
        if (d_comment_dirty && !d_updating_ui) {
            d_comment_dirty = false;
            applyDescription();
        }
    }

    QHeaderView *v_header = d_view_widget->verticalHeader();

    if (d_view_widget && watched == d_view_widget->viewport()) {
        if (event->type() == QEvent::MouseMove) {
            QMouseEvent *me = static_cast<QMouseEvent *>(event);
            if (d_cell_drag_candidate && !d_cell_drag_started
                && (me->buttons() & Qt::LeftButton)) {
                if ((me->pos() - d_cell_drag_start_pos).manhattanLength()
                    >= QApplication::startDragDistance()) {
                    d_cell_drag_started = true;
                    d_cell_drag_candidate = false;
                    if (d_edge_hover_cursor) {
                        d_view_widget->viewport()->unsetCursor();
                        d_edge_hover_cursor = false;
                    }
                    QList<int> cols = selectedColumnIndices(false);
                    if (cols.isEmpty() && d_cell_drag_col >= 0)
                        cols.append(d_cell_drag_col);
                    else if ((me->modifiers() & Qt::AltModifier) && d_cell_drag_col >= 0
                             && !cols.contains(d_cell_drag_col))
                        cols = QList<int> { d_cell_drag_col };
                    QPointer<TableView> self(this);
                    startColumnDrag(cols, d_cell_drag_col, d_view_widget->viewport());
                    if (!self)
                        return true;
                    d_cell_drag_started = false;
                    d_cell_drag_candidate = false;
                    d_cell_drag_was_edge = false;
                }
                return true;
            } else if (me->buttons() == Qt::NoButton) {
                const bool onEdge = isPointOnSelectionEdge(me->pos());
                if (onEdge != d_edge_hover_cursor) {
                    d_edge_hover_cursor = onEdge;
                    if (onEdge)
                        d_view_widget->viewport()->setCursor(Qt::OpenHandCursor);
                    else
                        d_view_widget->viewport()->unsetCursor();
                }
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            QMouseEvent *me = static_cast<QMouseEvent *>(event);
            d_cell_drag_candidate = false;
            d_cell_drag_started = false;
            d_cell_drag_was_edge = false;
            if (me->button() == Qt::LeftButton && d_table) {
                const QModelIndex idx = d_view_widget->indexAt(me->pos());
                const bool altHeld = (me->modifiers() & Qt::AltModifier);
                const bool edgeHit = !(me->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))
                        && isPointOnSelectionEdge(me->pos());
                if ((altHeld && (idx.isValid() || selectedColumnCount(false) > 0)) || edgeHit) {
                    d_cell_drag_candidate = true;
                    d_cell_drag_was_edge = edgeHit;
                    d_cell_drag_start_pos = me->pos();
                    d_cell_drag_col = idx.isValid() ? idx.column() : firstSelectedColumn(false);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            QMouseEvent *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton && (d_cell_drag_candidate || d_cell_drag_started)) {
                const bool wasCandidateOnly = d_cell_drag_candidate && !d_cell_drag_started;
                const bool wasEdge = d_cell_drag_was_edge;
                d_cell_drag_candidate = false;
                d_cell_drag_started = false;
                d_cell_drag_was_edge = false;
                if (wasCandidateOnly && wasEdge) {
                    const QModelIndex idx = d_view_widget->indexAt(me->pos());
                    if (idx.isValid()) {
                        d_view_widget->clearSelection();
                        d_view_widget->setCurrentIndex(idx);
                    }
                }
                return true;
            }
        } else if (event->type() == QEvent::Leave) {
            if (d_edge_hover_cursor) {
                d_view_widget->viewport()->unsetCursor();
                d_edge_hover_cursor = false;
            }
        } else if (d_origin_pro_style && event->type() == QEvent::ChildAdded) {
            QChildEvent *ce = static_cast<QChildEvent *>(event);
            if (QWidget *childW = qobject_cast<QWidget *>(ce->child())) {
                const QString cName = childW->objectName();
                if (cName == QLatin1String("ToriEmptyTableHintLabel")
                    || cName == QLatin1String("ToriEmptyTableActions")
                    || cName == QLatin1String("ToriPlotThisDataBar")) {
                    childW->installEventFilter(this);
                    childW->setProperty("_tg_hidden_by_origin_style", true);
                    childW->hide();
                }
            }
        }
    }

    if (watched == d_quick_bar && event
        && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
        if (event->type() == QEvent::Show) {
            ensureSubWindowActivationHook();
            scheduleQuickBarSync();
        }
        QToolButton *moreBtn =
                d_quick_bar ? d_quick_bar->findChild<QToolButton *>(
                        QStringLiteral("WorksheetMoreRoleBtn"))
                            : nullptr;
        updateWorksheetQuickBarMetrics(d_quick_bar, d_btn_role_x, d_btn_role_y, d_btn_role_yerr,
                                       moreBtn, d_btn_quick_plot_line, d_btn_quick_plot_lp,
                                       d_btn_quick_plot_scatter, d_btn_quick_add_graph,
                                       d_btn_quick_col_props, d_lbl_quick_fx);
    }

    if (d_table && event->type() == QEvent::ContextMenu) {
        QContextMenuEvent *cm_event = static_cast<QContextMenuEvent *>(event);
        QPoint global_pos = cm_event->globalPos();
        if (watched == v_header)
            d_table->showTableViewRowContextMenu(global_pos);
        else if (d_corner_btn && watched == d_corner_btn) {
            QPointer<TableView> self(this);
            QPointer<future::Table> tblGuard(d_table);
            SafeWidgetGuard<QMenu> cornerMenuGuard{ QPointer<QMenu>(new QMenu(d_corner_btn)) };
            if (!cornerMenuGuard.ptr)
                return true;
            QMenu *cornerMenu = cornerMenuGuard.ptr;
            QAction *actToggleHdr = cornerMenu->addAction(tr("Show/Hide Header Rows"));
            actToggleHdr->setCheckable(true);
            actToggleHdr->setChecked(areCommentsShown());
            QAction *actAutoFit = cornerMenu->addAction(tr("Auto &Column Width"));
            cornerMenu->addSeparator();
            QAction *actDims = cornerMenu->addAction(tr("Worksheet Dimensions..."));
            QAction *picked = cornerMenu->exec(global_pos);
            if (!self || !picked || !cornerMenuGuard.ptr)
                return true;
            if (picked == actToggleHdr) {
                self->toggleComments();
            } else if (picked == actAutoFit && self->d_model) {
                for (int c = 0; c < self->d_model->columnCount(); ++c)
                    self->autoExpandColumnWidthForHeader(c, true);
            } else if (picked == actDims && tblGuard) {
                tblGuard->dimensionsDialog();
            }
        } else if (watched == d_horizontal_header) {
            int col = d_horizontal_header->logicalIndexAt(cm_event->pos());
            if (col >= 0 && col < d_model->columnCount()) {
                if (!isColumnSelected(col, true)) {
                    QItemSelectionModel *sel_model = d_view_widget->selectionModel();
                    sel_model->clearSelection();
                    sel_model->select(
                            QItemSelection(d_model->index(0, col, QModelIndex()),
                                           d_model->index(d_model->rowCount() - 1, col,
                                                          QModelIndex())),
                            QItemSelectionModel::Select);
                }
                d_table->setCurrentColumn(col);
            }
            const int topH = d_horizontal_header->topHeaderHeight();
            if (d_horizontal_header->areCommentsShown() && col >= 0
                && col < d_model->columnCount() && cm_event->pos().y() >= topH) {
                const int lineH = qMax(1, d_horizontal_header->subRowLineHeight());
                const int maxRows = qMax(1, d_horizontal_header->subRowCount());
                const int subRow = qBound(0, (cm_event->pos().y() - topH - 2) / lineH,
                                          maxRows - 1);
                QPointer<TableView> self(this);
                QPointer<future::Table> tblGuard(d_table);
                QPointer<TableDoubleHeaderView> hdrGuard(d_horizontal_header);
                SafeWidgetGuard<QMenu> metaMenuGuard{
                    QPointer<QMenu>(new QMenu(d_horizontal_header))
                };
                if (!metaMenuGuard.ptr)
                    return true;
                QMenu *metaMenu = metaMenuGuard.ptr;
                QAction *actEdit = metaMenu->addAction(tr("&Edit Inline"));
                QAction *actClear = metaMenu->addAction(tr("Clea&r"));
                QAction *actCopy = metaMenu->addAction(tr("&Copy"));
                metaMenu->addSeparator();
                QAction *actFormula = metaMenu->addAction(tr("Set Column Values (F(x)=)..."));
                QAction *actProps = metaMenu->addAction(tr("Column Properties..."));
                QAction *picked = metaMenu->exec(global_pos);
                if (!self || !picked || !metaMenuGuard.ptr)
                    return true;
                Column *colPtr = (tblGuard && col >= 0 && col < tblGuard->columnCount())
                        ? tblGuard->column(col)
                        : nullptr;
                if (picked == actEdit) {
                    if (hdrGuard && tblGuard && col >= 0 && col < tblGuard->columnCount())
                        hdrGuard->beginInlineSubHeaderEdit(col, subRow);
                } else if (picked == actClear && colPtr) {
                    if (subRow == 0)
                        colPtr->setLongName(QString());
                    else if (subRow == 1)
                        colPtr->setUnits(QString());
                    else if (subRow == 2)
                        colPtr->setComment(QString());
                    else if (subRow == 3) {
                        if (::Table *legacyTbl = qobject_cast<::Table *>(self.data()))
                            legacyTbl->setCommand(col, QString());
                        else
                            colPtr->clearFormulas();
                    }
                    if (hdrGuard)
                        hdrGuard->scheduleRefresh();
                } else if (picked == actCopy && colPtr) {
                    QString txt;
                    if (subRow == 0)
                        txt = colPtr->longName();
                    else if (subRow == 1)
                        txt = colPtr->units();
                    else if (subRow == 2)
                        txt = colPtr->comment();
                    else if (subRow == 3)
                        txt = colPtr->formula(0);
                    if (QClipboard *cb = QApplication::clipboard())
                        cb->setText(txt);
                } else if ((picked == actFormula || picked == actProps) && tblGuard && col >= 0
                           && col < tblGuard->columnCount()) {
                    if (::Table *legacyTbl = qobject_cast<::Table *>(self.data()))
                        legacyTbl->showColumnPropertiesDialog(col);
                }
            } else {
                d_table->showTableViewColumnContextMenu(global_pos);
            }
        } else if (watched == d_view_widget)
            d_table->showTableViewContextMenu(global_pos);
        else
            return MyWidget::eventFilter(watched, event);

        return true;
    } else
        return MyWidget::eventFilter(watched, event);
}

bool TableView::formulaModeActive() const
{
    return d_model->formulaModeActive();
}

void TableView::activateFormulaMode(bool on)
{
    d_model->activateFormulaMode(on);
}

void TableView::goToNextColumn()
{
    if (!d_table || d_table->columnCount() == 0)
        return;

    QModelIndex idx = d_view_widget->currentIndex();
    int col = idx.column() + 1;
    if (col >= d_table->columnCount())
        col = 0;
    d_view_widget->setCurrentIndex(idx.sibling(idx.row(), col));
}

void TableView::goToPreviousColumn()
{
    if (!d_table || d_table->columnCount() == 0)
        return;

    QModelIndex idx = d_view_widget->currentIndex();
    int col = idx.column() - 1;
    if (col < 0)
        col = d_table->columnCount() - 1;
    d_view_widget->setCurrentIndex(idx.sibling(idx.row(), col));
}

void TableView::initWorksheetQuickBar(QWidget *parentWidget)
{
    d_quick_bar = new QFrame(parentWidget);
    d_quick_bar->setObjectName(QStringLiteral("WorksheetQuickBar"));
    d_quick_bar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    d_quick_bar->setStyleSheet(QStringLiteral(
            "#WorksheetQuickBar {"
            "  background: #F8FAFC;"
            "  border-bottom: 1px solid #CBD5E1;"
            "}"
            "#WorksheetQuickBar QFrame[wsPillGroup=\"true\"] {"
            "  background: #EEF2F7;"
            "  border: 1px solid #CBD5E1;"
            "  border-radius: 6px;"
            "}"
            "#WorksheetQuickBar QToolButton[wsRoleBtn=\"true\"] {"
            "  background: #FFFFFF;"
            "  color: #334155;"
            "  border: 1px solid #D5DEE8;"
            "  border-radius: 4px;"
            "  padding: 1px 4px;"
            "  min-height: 24px;"
            "  max-height: 26px;"
            "  font-family: 'Segoe UI', 'Yu Gothic UI', 'Meiryo UI', sans-serif;"
            "  font-size: 10.8pt;"
            "  font-weight: 600;"
            "}"
            "#WorksheetQuickBar QToolButton[wsRoleKind=\"x\"] { border-bottom: 3px solid #0EA5E9; }"
            "#WorksheetQuickBar QToolButton[wsRoleKind=\"y\"] { border-bottom: 3px solid #16A34A; }"
            "#WorksheetQuickBar QToolButton[wsRoleKind=\"yerr\"] { border-bottom: 3px solid #F59E0B; }"
            "#WorksheetQuickBar QToolButton#WorksheetMoreRoleBtn::menu-indicator {"
            "  image: none;"
            "  width: 0px;"
            "}"
            "#WorksheetQuickBar QToolButton#WorksheetQuickToolsBtn {"
            "  padding: 1px 16px 1px 5px;"
            "}"
            "#WorksheetQuickBar QToolButton#WorksheetQuickToolsBtn::menu-indicator {"
            "  subcontrol-origin: padding;"
            "  subcontrol-position: right center;"
            "  right: 4px;"
            "  width: 8px;"
            "}"
            "#WorksheetQuickBar QToolButton[wsRoleBtn=\"true\"]:hover {"
            "  background: #EFF6FF;"
            "  border-color: #93C5FD;"
            "  color: #1D4ED8;"
            "}"
            "#WorksheetQuickBar QToolButton[wsRoleBtn=\"true\"]:checked {"
            "  background: #2563EB;"
            "  border-color: #1D4ED8;"
            "  color: #FFFFFF;"
            "}"
            "#WorksheetQuickBar QToolButton[wsRoleKind=\"x\"]:checked {"
            "  background: #0284C7;"
            "  border-color: #0369A1;"
            "  color: #FFFFFF;"
            "}"
            "#WorksheetQuickBar QToolButton[wsRoleKind=\"y\"]:checked {"
            "  background: #16A34A;"
            "  border-color: #15803D;"
            "  color: #FFFFFF;"
            "}"
            "#WorksheetQuickBar QToolButton[wsRoleKind=\"yerr\"]:checked {"
            "  background: #D97706;"
            "  border-color: #B45309;"
            "  color: #FFFFFF;"
            "}"
            "#WorksheetQuickBar QToolButton[wsPlotBtn=\"true\"] {"
            "  background: #FFFFFF;"
            "  color: #1E293B;"
            "  border: 1px solid #D5DEE8;"
            "  border-radius: 4px;"
            "  padding: 1px 4px;"
            "  min-height: 24px;"
            "  max-height: 26px;"
            "  font-family: 'Segoe UI', 'Yu Gothic UI', 'Meiryo UI', sans-serif;"
            "  font-size: 10.8pt;"
            "  font-weight: 600;"
            "}"
            "#WorksheetQuickBar QToolButton[wsPlotBtn=\"true\"]:hover {"
            "  background: #EFF6FF;"
            "  border-color: #60A5FA;"
            "  color: #1D4ED8;"
            "}"
            "#WorksheetQuickBar QToolButton[wsPlotBtn=\"true\"]:checked {"
            "  background: #DBEAFE;"
            "  border-color: #3B82F6;"
            "  color: #1E40AF;"
            "}"
            "#WorksheetQuickBar QToolButton[wsAddBtn=\"true\"] {"
            "  background: #EFF6FF;"
            "  color: #1D4ED8;"
            "  border: 1px solid #93C5FD;"
            "  border-radius: 4px;"
            "  padding: 1px 18px 1px 6px;"
            "  min-height: 24px;"
            "  max-height: 26px;"
            "  font-family: 'Segoe UI', 'Yu Gothic UI', 'Meiryo UI', sans-serif;"
            "  font-size: 10.8pt;"
            "  font-weight: 700;"
            "}"
            "#WorksheetQuickBar QToolButton[wsAddBtn=\"true\"]:hover {"
            "  background: #DBEAFE;"
            "  border-color: #3B82F6;"
            "}"
            "#WorksheetQuickBar QToolButton[wsAddBtn=\"true\"]::menu-button {"
            "  subcontrol-origin: border;"
            "  subcontrol-position: top right;"
            "  width: 15px;"
            "  border: none;"
            "  border-left: 1px solid #93C5FD;"
            "  border-top-right-radius: 4px;"
            "  border-bottom-right-radius: 4px;"
            "  background: transparent;"
            "}"
            "#WorksheetQuickBar QToolButton[wsAddBtn=\"true\"]::menu-button:hover {"
            "  background: #DBEAFE;"
            "}"
            "#WorksheetQuickBar QLineEdit#WorksheetQuickFormulaEdit {"
            "  background: #FFFFFF;"
            "  color: #0F172A;"
            "  border: 1px solid #CBD5E1;"
            "  border-radius: 5px;"
            "  padding: 1px 7px;"
            "  min-height: 25px;"
            "  max-height: 27px;"
            "  font-family: 'Consolas', 'Segoe UI', 'Yu Gothic UI', sans-serif;"
            "  font-size: 11pt;"
            "}"
            "#WorksheetQuickBar QLineEdit#WorksheetQuickFormulaEdit:focus {"
            "  border-color: #2563EB;"
            "}"
            "#WorksheetQuickBar QLineEdit#WorksheetQuickFormulaEdit[wsFormulaError=\"true\"] {"
            "  border-color: #DC2626;"
            "  background: #FEF2F2;"
            "}"
            "#WorksheetQuickBar QToolButton[wsFxBtn=\"true\"] {"
            "  background: #FFFFFF;"
            "  color: #334155;"
            "  border: 1px solid #CBD5E1;"
            "  border-radius: 4px;"
            "  padding: 1px 6px;"
            "  min-height: 23px;"
            "  max-height: 25px;"
            "  font-family: 'Segoe UI', 'Yu Gothic UI', 'Meiryo UI', sans-serif;"
            "  font-size: 9.8pt;"
            "  font-weight: 600;"
            "}"
            "#WorksheetQuickBar QToolButton[wsFxBtn=\"true\"]:hover {"
            "  background: #EFF6FF;"
            "  border-color: #60A5FA;"
            "  color: #1D4ED8;"
            "}"
            "#WorksheetQuickBar QToolButton[wsFxMenuBtn=\"true\"] {"
            "  padding: 1px 15px 1px 6px;"
            "}"
            "#WorksheetQuickBar QToolButton[wsFxMenuBtn=\"true\"]::menu-indicator {"
            "  subcontrol-origin: padding;"
            "  subcontrol-position: right center;"
            "  right: 4px;"
            "  width: 8px;"
            "}"
            "#WorksheetQuickBar QToolButton#WorksheetQuickAddGraphBtn {"
            "  padding-right: 17px;"
            "}"));

    QVBoxLayout *qv = new QVBoxLayout(d_quick_bar);
    qv->setContentsMargins(6, 4, 6, 4);
    qv->setSpacing(4);

    QWidget *row1Widget = new QWidget(d_quick_bar);
    row1Widget->setObjectName(QStringLiteral("WorksheetQuickRow1"));
    QHBoxLayout *qh1 = new QHBoxLayout(row1Widget);
    qh1->setContentsMargins(0, 0, 0, 0);
    qh1->setSpacing(6);

    auto makePillGroup = [row1Widget](const QString &objName, QHBoxLayout *&outLay) -> QFrame * {
        QFrame *grp = new QFrame(row1Widget);
        grp->setObjectName(objName);
        grp->setProperty("wsPillGroup", true);
        outLay = new QHBoxLayout(grp);
        outLay->setContentsMargins(3, 2, 3, 2);
        outLay->setSpacing(2);
        return grp;
    };

    QHBoxLayout *roleLay = nullptr;
    QFrame *roleGroup = makePillGroup(QStringLiteral("WorksheetRoleGroup"), roleLay);

    auto makeRolePill = [this, roleGroup](int roleCode) -> QToolButton * {
        QToolButton *b = new QToolButton(roleGroup);
        b->setCheckable(true);
        b->setAutoRaise(false);
        b->setCursor(Qt::PointingHandCursor);
        b->setProperty("wsRoleBtn", true);
        connect(b, &QToolButton::clicked, this, [this, roleCode]() {
            applyQuickColumnRole(roleCode);
        });
        return b;
    };

    d_btn_role_x = makeRolePill(QuickRoleX);
    d_btn_role_x->setObjectName(QStringLiteral("WorksheetRoleXBtn"));
    d_btn_role_y = makeRolePill(QuickRoleY);
    d_btn_role_y->setObjectName(QStringLiteral("WorksheetRoleYBtn"));
    d_btn_role_yerr = makeRolePill(QuickRoleYErr);
    d_btn_role_yerr->setObjectName(QStringLiteral("WorksheetRoleYErrBtn"));
    // colour accents keep X / Y / ±Y distinguishable even in the compact layout
    d_btn_role_x->setProperty("wsRoleKind", QStringLiteral("x"));
    d_btn_role_y->setProperty("wsRoleKind", QStringLiteral("y"));
    d_btn_role_yerr->setProperty("wsRoleKind", QStringLiteral("yerr"));
    d_btn_role_xerr = makeRolePill(QuickRoleXErr);
    d_btn_role_xerr->setObjectName(QStringLiteral("WorksheetRoleXErrBtn"));
    d_btn_role_z = makeRolePill(QuickRoleZ);
    d_btn_role_z->setObjectName(QStringLiteral("WorksheetRoleZBtn"));
    d_btn_role_label = makeRolePill(QuickRoleLabel);
    d_btn_role_label->setObjectName(QStringLiteral("WorksheetRoleLabelBtn"));
    d_btn_role_none = makeRolePill(QuickRoleNone);
    d_btn_role_none->setObjectName(QStringLiteral("WorksheetRoleNoneBtn"));

    // Secondary roles live inside the compact More popup so Row 1 never elides to "..."
    d_btn_role_xerr->hide();
    d_btn_role_z->hide();
    d_btn_role_label->hide();
    d_btn_role_none->hide();

    roleLay->addWidget(d_btn_role_x);
    roleLay->addWidget(d_btn_role_y);
    roleLay->addWidget(d_btn_role_yerr);

    QToolButton *moreRoleBtn = new QToolButton(roleGroup);
    moreRoleBtn->setObjectName(QStringLiteral("WorksheetMoreRoleBtn"));
    moreRoleBtn->setPopupMode(QToolButton::InstantPopup);
    moreRoleBtn->setCheckable(true);
    moreRoleBtn->setAutoRaise(false);
    moreRoleBtn->setCursor(Qt::PointingHandCursor);
    moreRoleBtn->setProperty("wsRoleBtn", true);
    QMenu *moreMenu = new QMenu(moreRoleBtn);
    const int secondaryRoles[] = { QuickRoleYErr, QuickRoleXErr, QuickRoleZ, QuickRoleLabel,
                                   QuickRoleNone };
    for (int rc : secondaryRoles) {
        QAction *act = moreMenu->addAction(QString());
        act->setCheckable(true);
        act->setData(rc);
        if (rc == QuickRoleYErr)
            act->setVisible(false);
        connect(act, &QAction::triggered, this, [this, rc]() { applyQuickColumnRole(rc); });
    }
    moreRoleBtn->setMenu(moreMenu);
    roleLay->addWidget(moreRoleBtn);
    qh1->addWidget(roleGroup);

    QHBoxLayout *plotLay = nullptr;
    QFrame *plotGroup = makePillGroup(QStringLiteral("WorksheetPlotGroup"), plotLay);

    auto makePlotBtn = [plotGroup](const char *propName) -> QToolButton * {
        QToolButton *b = new QToolButton(plotGroup);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setIconSize(QSize(14, 14));
        b->setAutoRaise(false);
        b->setCursor(Qt::PointingHandCursor);
        b->setProperty(propName, true);
        return b;
    };

    d_btn_quick_plot_line = makePlotBtn("wsPlotBtn");
    d_btn_quick_plot_line->setObjectName(QStringLiteral("WorksheetQuickPlotLineBtn"));
    connect(d_btn_quick_plot_line, &QToolButton::clicked, this,
            [this]() { triggerQuickPlot(Graph::Line); });
    plotLay->addWidget(d_btn_quick_plot_line);

    d_btn_quick_plot_lp = makePlotBtn("wsPlotBtn");
    d_btn_quick_plot_lp->setObjectName(QStringLiteral("WorksheetQuickPlotLineSymbolBtn"));
    connect(d_btn_quick_plot_lp, &QToolButton::clicked, this,
            [this]() { triggerQuickPlot(Graph::LineSymbols); });
    plotLay->addWidget(d_btn_quick_plot_lp);

    d_btn_quick_plot_scatter = makePlotBtn("wsPlotBtn");
    d_btn_quick_plot_scatter->setObjectName(QStringLiteral("WorksheetQuickPlotScatterBtn"));
    connect(d_btn_quick_plot_scatter, &QToolButton::clicked, this,
            [this]() { triggerQuickPlot(Graph::Scatter); });
    plotLay->addWidget(d_btn_quick_plot_scatter);

    d_btn_quick_add_graph = makePlotBtn("wsAddBtn");
    d_btn_quick_add_graph->setObjectName(QStringLiteral("WorksheetQuickAddGraphBtn"));
    d_btn_quick_add_graph->setPopupMode(QToolButton::MenuButtonPopup);
    d_menu_quick_add_graph = new QMenu(d_btn_quick_add_graph);
    connect(d_menu_quick_add_graph, &QMenu::aboutToShow, this, [this]() {
        ::Table *legacyTbl = qobject_cast<::Table *>(this);
        populateAddToGraphMenu(d_menu_quick_add_graph, legacyTbl, this, false);
    });
    d_btn_quick_add_graph->setMenu(d_menu_quick_add_graph);
    connect(d_btn_quick_add_graph, &QToolButton::clicked, this,
            [this]() { triggerQuickAddToGraph(); });
    plotLay->addWidget(d_btn_quick_add_graph);
    qh1->addWidget(plotGroup);

    qh1->addStretch(1);

    QHBoxLayout *settingsLay = nullptr;
    QFrame *settingsGroup = makePillGroup(QStringLiteral("WorksheetSettingsGroup"), settingsLay);
    QToolButton *btnAddCol = new QToolButton(settingsGroup);
    btnAddCol->setObjectName(QStringLiteral("WorksheetQuickAddColumnBtn"));
    btnAddCol->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    btnAddCol->setIconSize(QSize(14, 14));
    btnAddCol->setAutoRaise(false);
    btnAddCol->setCursor(Qt::PointingHandCursor);
    btnAddCol->setProperty("wsPlotBtn", true);
    connect(btnAddCol, &QToolButton::clicked, this, [this]() {
        if (d_table && d_table->canGrowTo(d_table->rowCount(), qint64(d_table->columnCount()) + 1)) {
            d_table->addColumn();
            if (d_horizontal_header)
                d_horizontal_header->refresh();
            syncQuickBarState();
        }
    });
    settingsLay->addWidget(btnAddCol);

    QToolButton *btnTools = new QToolButton(settingsGroup);
    btnTools->setObjectName(QStringLiteral("WorksheetQuickToolsBtn"));
    btnTools->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    btnTools->setIconSize(QSize(14, 14));
    btnTools->setPopupMode(QToolButton::InstantPopup);
    btnTools->setAutoRaise(false);
    btnTools->setCursor(Qt::PointingHandCursor);
    btnTools->setProperty("wsPlotBtn", true);
    QMenu *toolsMenu = new QMenu(btnTools);
    QAction *actFindReplace = toolsMenu->addAction(tr("Find / Replace..."));
    actFindReplace->setData(QStringLiteral("find_replace"));
    actFindReplace->setIcon(IconLoader::duotoneIcon(QStringLiteral("find"), 14, false));
    connect(actFindReplace, &QAction::triggered, this, [this]() {
        if (::Table *legacyTbl = qobject_cast<::Table *>(this))
            legacyTbl->showFindReplaceDialog(true);
    });
    QAction *actFind = toolsMenu->addAction(tr("Find..."));
    actFind->setData(QStringLiteral("find"));
    connect(actFind, &QAction::triggered, this, [this]() {
        if (::Table *legacyTbl = qobject_cast<::Table *>(this))
            legacyTbl->showFindReplaceDialog(false);
    });
    QAction *actFillDown = toolsMenu->addAction(tr("Fill Down"));
    actFillDown->setData(QStringLiteral("fill_down"));
    connect(actFillDown, &QAction::triggered, this, [this]() {
        if (::Table *legacyTbl = qobject_cast<::Table *>(this))
            legacyTbl->fillSelectionDown();
    });
    toolsMenu->addSeparator();
    QAction *actReimport = toolsMenu->addAction(tr("Re-import from Source"));
    actReimport->setData(QStringLiteral("reimport"));
    actReimport->setIcon(IconLoader::duotoneIcon(QStringLiteral("import-csv"), 14, false));
    connect(actReimport, &QAction::triggered, this, [this]() {
        if (::Table *legacyTbl = qobject_cast<::Table *>(this)) {
            if (legacyTbl->metaObject()->indexOfMethod("reimportFromSource()") >= 0)
                QMetaObject::invokeMethod(legacyTbl, "reimportFromSource");
        }
    });
    connect(toolsMenu, &QMenu::aboutToShow, this,
            [this, actFindReplace, actFind, actFillDown, actReimport]() {
                ::Table *legacyTbl = qobject_cast<::Table *>(this);
                const bool hasLegacy = (legacyTbl != nullptr);
                actFindReplace->setEnabled(hasLegacy);
                actFind->setEnabled(hasLegacy);
                actFillDown->setEnabled(hasLegacy);
                bool canReimport = false;
                if (hasLegacy
                    && legacyTbl->metaObject()->indexOfMethod("reimportFromSource()") >= 0) {
                    canReimport = true;
                    if (legacyTbl->metaObject()->indexOfMethod("hasImportSource()") >= 0) {
                        bool hasSrc = false;
                        if (QMetaObject::invokeMethod(legacyTbl, "hasImportSource",
                                                      Qt::DirectConnection,
                                                      Q_RETURN_ARG(bool, hasSrc))) {
                            canReimport = hasSrc;
                        }
                    }
                }
                actReimport->setEnabled(canReimport);
            });
    btnTools->setMenu(toolsMenu);
    settingsLay->addWidget(btnTools);

    d_btn_quick_col_props = new QToolButton(settingsGroup);
    d_btn_quick_col_props->setObjectName(QStringLiteral("WorksheetQuickColPropsBtn"));
    d_btn_quick_col_props->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    d_btn_quick_col_props->setCheckable(true);
    d_btn_quick_col_props->setAutoRaise(false);
    d_btn_quick_col_props->setCursor(Qt::PointingHandCursor);
    d_btn_quick_col_props->setProperty("wsPlotBtn", true);
    connect(d_btn_quick_col_props, &QToolButton::clicked, this,
            [this]() { toggleControlTabBar(); });
    settingsLay->addWidget(d_btn_quick_col_props);
    qh1->addWidget(settingsGroup);

    qv->addWidget(row1Widget);

    QWidget *row1WrapWidget = new QWidget(d_quick_bar);
    row1WrapWidget->setObjectName(QStringLiteral("WorksheetQuickRow1Wrap"));
    QHBoxLayout *qh1Wrap = new QHBoxLayout(row1WrapWidget);
    qh1Wrap->setContentsMargins(0, 0, 0, 0);
    qh1Wrap->setSpacing(4);
    qh1Wrap->addStretch(1);
    row1WrapWidget->hide();
    qv->addWidget(row1WrapWidget);

    // Third row: only used on extremely narrow worksheets so nothing is ever clipped
    QWidget *row2WrapWidget = new QWidget(d_quick_bar);
    row2WrapWidget->setObjectName(QStringLiteral("WorksheetQuickRow2Wrap"));
    QHBoxLayout *qh2Wrap = new QHBoxLayout(row2WrapWidget);
    qh2Wrap->setContentsMargins(0, 0, 0, 0);
    qh2Wrap->setSpacing(4);
    row2WrapWidget->hide();
    qv->addWidget(row2WrapWidget);

    // Row 2: Unclipped F(x) = Formula Bar spanning full worksheet width
    QHBoxLayout *qh2 = new QHBoxLayout();
    qh2->setContentsMargins(0, 0, 0, 0);
    qh2->setSpacing(5);

    d_lbl_quick_fx = new QLabel(QStringLiteral("F(x) ="), d_quick_bar);
    d_lbl_quick_fx->setStyleSheet(QStringLiteral(
            "color: #1D4ED8; font-family: 'Segoe UI', 'Yu Gothic UI', sans-serif; font-size: 11pt; "
            "font-weight: 700; padding-left: 2px; background: transparent;"));
    d_lbl_quick_fx->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    qh2->addWidget(d_lbl_quick_fx);

    d_edit_quick_fx = new QLineEdit(d_quick_bar);
    d_edit_quick_fx->setObjectName(QStringLiteral("WorksheetQuickFormulaEdit"));
    d_edit_quick_fx->setMinimumWidth(80);
    d_edit_quick_fx->setClearButtonEnabled(true);
    d_edit_quick_fx->installEventFilter(this);
    connect(d_edit_quick_fx, &QLineEdit::textEdited, this,
            [this](const QString &) { d_quick_fx_dirty = true; });
    connect(d_edit_quick_fx, &QLineEdit::returnPressed, this, [this]() { applyQuickFormula(); });
    qh2->addWidget(d_edit_quick_fx, 1);

    auto makeFxBtn = [this](const QString &objName, bool isMenu) -> QToolButton * {
        QToolButton *b = new QToolButton(d_quick_bar);
        b->setObjectName(objName);
        b->setAutoRaise(false);
        b->setCursor(Qt::PointingHandCursor);
        b->setProperty("wsFxBtn", true);
        if (isMenu) {
            b->setProperty("wsFxMenuBtn", true);
            b->setPopupMode(QToolButton::InstantPopup);
        }
        return b;
    };

    d_btn_quick_fx_col = makeFxBtn(QStringLiteral("WorksheetQuickFxColBtn"), true);
    QMenu *fxColMenu = new QMenu(d_btn_quick_fx_col);
    connect(fxColMenu, &QMenu::aboutToShow, this, [this, fxColMenu]() {
        fxColMenu->clear();
        if (!d_table)
            return;
        for (int i = 0; i < d_table->columnCount(); ++i) {
            Column *c = d_table->column(i);
            if (!c)
                continue;
            const QString cName = c->name();
            const QString ln = c->longName().trimmed();
            const QString un = c->units().trimmed();
            QString label = cName;
            if (!ln.isEmpty() && !un.isEmpty())
                label = QStringLiteral("%1 [%2 / %3]").arg(cName, ln, un);
            else if (!ln.isEmpty())
                label = QStringLiteral("%1 [%2]").arg(cName, ln);
            else if (!un.isEmpty())
                label = QStringLiteral("%1 [/ %2]").arg(cName, un);
            QString escaped = cName;
            escaped.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
            escaped.replace(QLatin1Char('"'), QLatin1String("\\\""));
            const QString refStr = QStringLiteral("col(\"%1\")").arg(escaped);
            QAction *act = fxColMenu->addAction(label);
            connect(act, &QAction::triggered, this,
                    [this, refStr]() { insertQuickFxSnippet(refStr); });
        }
    });
    d_btn_quick_fx_col->setMenu(fxColMenu);
    qh2->addWidget(d_btn_quick_fx_col);

    d_btn_quick_fx_func = makeFxBtn(QStringLiteral("WorksheetQuickFxFuncBtn"), true);
    QMenu *fxFuncMenu = new QMenu(d_btn_quick_fx_func);
    struct FxFuncSpec
    {
        const char *expr;
        int selOffset;
        int selLen;
    };
    static const FxFuncSpec kFxFuncs[] = {
        { "sin(x)", 4, 1 },
        { "cos(x)", 4, 1 },
        { "tan(x)", 4, 1 },
        { "exp(x)", 4, 1 },
        { "ln(x)", 3, 1 },
        { "log10(x)", 6, 1 },
        { "sqrt(x)", 5, 1 },
        { "abs(x)", 4, 1 },
        { "pow(x, y)", 4, 1 },
        { "avg(col(\"1\"), col(\"2\"))", 9, 1 },
        { "sum(col(\"1\"), col(\"2\"))", 9, 1 },
    };
    for (const FxFuncSpec &spec : kFxFuncs) {
        const QString expr = QString::fromLatin1(spec.expr);
        QAction *act = fxFuncMenu->addAction(expr);
        const int off = spec.selOffset;
        const int len = spec.selLen;
        connect(act, &QAction::triggered, this,
                [this, expr, off, len]() { insertQuickFxSnippet(expr, off, len); });
    }
    d_btn_quick_fx_func->setMenu(fxFuncMenu);
    qh2->addWidget(d_btn_quick_fx_func);

    d_btn_quick_fx_apply = makeFxBtn(QStringLiteral("WorksheetQuickFxApplyBtn"), false);
    connect(d_btn_quick_fx_apply, &QToolButton::clicked, this, [this]() { applyQuickFormula(); });
    qh2->addWidget(d_btn_quick_fx_apply);

    d_btn_quick_fx_cancel = makeFxBtn(QStringLiteral("WorksheetQuickFxCancelBtn"), false);
    connect(d_btn_quick_fx_cancel, &QToolButton::clicked, this, [this]() { cancelQuickFormula(); });
    qh2->addWidget(d_btn_quick_fx_cancel);

    qv->addLayout(qh2);

    d_quick_bar->installEventFilter(this);
}

void TableView::initOriginWorksheetTabBar(QWidget *parentWidget)
{
    d_origin_tab_bar = new QFrame(parentWidget);
    d_origin_tab_bar->setObjectName(QStringLiteral("OriginWorksheetTabBar"));
    d_origin_tab_bar->setAccessibleName(tr("Worksheet Tab Bar"));
    d_origin_tab_bar->setFixedHeight(26);
    d_origin_tab_bar->setStyleSheet(QStringLiteral(
            "QFrame#OriginWorksheetTabBar {"
            "  background-color: #E3E7EE;"
            "  border-top: 1px solid #BFC6D1;"
            "}"
            "QFrame#OriginWorksheetTabBar QToolButton {"
            "  background-color: transparent;"
            "  color: #334155;"
            "  border: 1px solid transparent;"
            "  border-radius: 0px;"
            "  padding: 0px 3px;"
            "  font-size: 10.5pt;"
            "  font-weight: 600;"
            "}"
            "QFrame#OriginWorksheetTabBar QToolButton:hover {"
            "  background-color: #D6E6F9;"
            "  border: 1px solid #7BA4D8;"
            "  color: #0F172A;"
            "}"
            "QFrame#OriginWorksheetTabBar QPushButton#OriginSheetTabBtn {"
            "  background-color: #FFFFFF;"
            "  color: #0F172A;"
            "  border: 1px solid #BFC6D1;"
            "  border-top: none;"
            "  border-bottom: 2px solid #0078D7;"
            "  border-radius: 0px;"
            "  padding: 0px 12px;"
            "  font-size: 10.5pt;"
            "  font-weight: 600;"
            "  min-height: 22px;"
            "  max-height: 24px;"
            "}"));

    QHBoxLayout *lay = new QHBoxLayout(d_origin_tab_bar);
    lay->setContentsMargins(2, 0, 4, 1);
    lay->setSpacing(1);

    d_origin_sheet_prev_btn = new QToolButton(d_origin_tab_bar);
    d_origin_sheet_prev_btn->setObjectName(QStringLiteral("OriginSheetPrevBtn"));
    d_origin_sheet_prev_btn->setArrowType(Qt::LeftArrow);
    d_origin_sheet_prev_btn->setFixedSize(22, 23);
    d_origin_sheet_prev_btn->setFocusPolicy(Qt::NoFocus);
    d_origin_sheet_prev_btn->setEnabled(false);
    d_origin_sheet_prev_btn->setToolTip(tr("Previous Sheet"));
    d_origin_sheet_prev_btn->setAccessibleName(tr("Previous Sheet"));
    lay->addWidget(d_origin_sheet_prev_btn);

    d_origin_sheet_next_btn = new QToolButton(d_origin_tab_bar);
    d_origin_sheet_next_btn->setObjectName(QStringLiteral("OriginSheetNextBtn"));
    d_origin_sheet_next_btn->setArrowType(Qt::RightArrow);
    d_origin_sheet_next_btn->setFixedSize(22, 23);
    d_origin_sheet_next_btn->setFocusPolicy(Qt::NoFocus);
    d_origin_sheet_next_btn->setEnabled(false);
    d_origin_sheet_next_btn->setToolTip(tr("Next Sheet"));
    d_origin_sheet_next_btn->setAccessibleName(tr("Next Sheet"));
    lay->addWidget(d_origin_sheet_next_btn);

    lay->addSpacing(3);

    d_origin_sheet_tab_btn = new QPushButton(QString(), d_origin_tab_bar);
    d_origin_sheet_tab_btn->setObjectName(QStringLiteral("OriginSheetTabBtn"));
    d_origin_sheet_tab_btn->setCheckable(true);
    d_origin_sheet_tab_btn->setChecked(true);
    d_origin_sheet_tab_btn->setFocusPolicy(Qt::NoFocus);
    d_origin_sheet_tab_btn->setCursor(Qt::PointingHandCursor);
    d_origin_sheet_tab_btn->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(d_origin_sheet_tab_btn, &QPushButton::clicked, this, [this]() {
        if (d_origin_sheet_tab_btn && !d_origin_sheet_tab_btn->isChecked()) {
            QSignalBlocker sb(d_origin_sheet_tab_btn);
            d_origin_sheet_tab_btn->setChecked(true);
        }
        if (d_view_widget)
            d_view_widget->setFocus();
    });
    connect(d_origin_sheet_tab_btn, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &pos) {
                if (!d_origin_sheet_tab_btn || ApplicationWindow::isNonInteractiveContext(this))
                    return;
                ApplicationWindow *app = findOwningAppWindow(this);
                ::Table *tbl = qobject_cast<::Table *>(this);
                if (!app || !tbl)
                    return;
                if (WorkbookManager *wm = WorkbookManager::instance(app)) {
                    QPointer<QMenu> menu = new QMenu(d_origin_sheet_tab_btn);
                    wm->buildSheetMenu(menu, tbl, true);
                    menu->exec(d_origin_sheet_tab_btn->mapToGlobal(pos));
                    if (menu)
                        delete menu.data();
                }
            });
    lay->addWidget(d_origin_sheet_tab_btn);

    lay->addSpacing(2);

    d_origin_sheet_add_btn = new QToolButton(d_origin_tab_bar);
    d_origin_sheet_add_btn->setObjectName(QStringLiteral("OriginSheetAddBtn"));
    d_origin_sheet_add_btn->setText(QStringLiteral("+"));
    d_origin_sheet_add_btn->setFixedSize(22, 23);
    d_origin_sheet_add_btn->setFocusPolicy(Qt::NoFocus);
    d_origin_sheet_add_btn->setCursor(Qt::PointingHandCursor);
    d_origin_sheet_add_btn->setToolTip(tr("Add New Sheet"));
    d_origin_sheet_add_btn->setAccessibleName(tr("Add New Sheet"));
    connect(d_origin_sheet_add_btn, &QToolButton::clicked, this, [this]() {
        ApplicationWindow *app = findOwningAppWindow(this);
        ::Table *tbl = qobject_cast<::Table *>(this);
        if (app && tbl) {
            if (WorkbookManager *wm = WorkbookManager::instance(app)) {
                QString bkName = wm->bookOf(tbl);
                if (bkName.isEmpty()) {
                    bkName = tbl->name();
                    wm->createBookFromTables(bkName, QList<::Table *>() << tbl, tbl);
                    bkName = wm->bookOf(tbl);
                }
                if (!bkName.isEmpty())
                    wm->addSheet(bkName, QString(), -1, true);
                return;
            }
        }
        if (d_table && d_table->canGrowTo(d_table->rowCount(), qint64(d_table->columnCount()) + 1))
            d_table->addColumn();
    });
    lay->addWidget(d_origin_sheet_add_btn);
    lay->addStretch(1);

    d_origin_tab_bar->setVisible(false);
    syncOriginWorksheetTabBar();
}

void TableView::syncOriginWorksheetTabBar()
{
    if (!d_origin_sheet_tab_btn)
        return;
    ApplicationWindow *app = findOwningAppWindow(this);
    ::Table *tbl = qobject_cast<::Table *>(this);
    WorkbookManager *wm = app ? WorkbookManager::existing(app) : nullptr;
    const bool inWorkbook = (wm && tbl && !wm->bookOf(tbl).isEmpty());
    if (d_origin_tab_bar)
        d_origin_tab_bar->setVisible(d_origin_pro_style && !inWorkbook);

    const QString sheetName = WorkbookManager::effectiveSheetDisplayLabel(app, tbl);
    d_origin_sheet_tab_btn->setText(sheetName);
    d_origin_sheet_tab_btn->setAccessibleName(sheetName);
    if (app && tbl) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshObjectTree();
    }
}

QString TableView::originLongNameHeaderLabel() const
{
    return TableCommentsHeaderView::tr("Long Name");
}

void TableView::syncQuickBarState()
{
    d_quick_bar_sync_pending = false; // a scheduled sync would only repeat this one
    if (!d_quick_bar)
        return;

    if (d_btn_quick_col_props) {
        QSignalBlocker sb(d_btn_quick_col_props);
        d_btn_quick_col_props->setChecked(d_control_tabs && d_control_tabs->isVisible());
    }

    QList<Column *> cols;
    if (d_table && d_view_widget && d_view_widget->selectionModel()) {
        cols = selectedColumns(false);
        const int curIdx = d_view_widget->selectionModel()->currentIndex().column();
        if (cols.isEmpty() && curIdx >= 0 && curIdx < d_table->columnCount()) {
            if (Column *cc = d_table->column(curIdx))
                cols.append(cc);
        }
        if (cols.isEmpty() && d_table->columnCount() > 0) {
            if (Column *c0 = d_table->column(0))
                cols.append(c0);
        }
    }

    Column *activeCol = nullptr;
    if (d_table && d_view_widget && d_view_widget->selectionModel()) {
        const int curIdx = d_view_widget->selectionModel()->currentIndex().column();
        if (curIdx >= 0 && curIdx < d_table->columnCount())
            activeCol = d_table->column(curIdx);
    }
    if (!activeCol && !cols.isEmpty())
        activeCol = cols.first();

    if (d_edit_quick_fx) {
        d_edit_quick_fx->setEnabled(activeCol != nullptr);
        if (!d_edit_quick_fx->hasFocus() && !d_quick_fx_dirty) {
            QSignalBlocker sb(d_edit_quick_fx);
            QString fxStr;
            if (activeCol) {
                const QList<Interval<int>> fIntervals = activeCol->formulaIntervals();
                for (const Interval<int> &iv : fIntervals) {
                    const QString f = activeCol->formula(iv.start()).trimmed();
                    if (!f.isEmpty()) {
                        fxStr = f;
                        break;
                    }
                }
                if (fxStr.isEmpty())
                    fxStr = activeCol->formula(0).trimmed();
            }
            d_edit_quick_fx->setText(fxStr);
            const QString colErr = activeCol ? activeCol->formulaError().trimmed() : QString();
            const bool hasErr = !colErr.isEmpty();
            if (d_edit_quick_fx->property("wsFormulaError").toBool() != hasErr) {
                d_edit_quick_fx->setProperty("wsFormulaError", hasErr);
                if (QStyle *st = d_edit_quick_fx->style()) {
                    st->unpolish(d_edit_quick_fx);
                    st->polish(d_edit_quick_fx);
                }
            }
            d_edit_quick_fx->setToolTip(
                    hasErr ? colErr
                           : tr("Enter formula for selected column(s) and press Enter to recalculate"));
        }
    }
    const bool hasActiveCol = (activeCol != nullptr);
    if (d_btn_quick_fx_col)
        d_btn_quick_fx_col->setEnabled(hasActiveCol);
    if (d_btn_quick_fx_func)
        d_btn_quick_fx_func->setEnabled(hasActiveCol);
    if (d_btn_quick_fx_apply)
        d_btn_quick_fx_apply->setEnabled(hasActiveCol);
    if (d_btn_quick_fx_cancel)
        d_btn_quick_fx_cancel->setEnabled(hasActiveCol);

    if (d_btn_quick_add_graph) {
        ensureSubWindowActivationHook();
        const QList<MultiLayer *> graphs = open2DGraphs(findOwningAppWindow(this));
        if (!graphs.isEmpty()) {
            const QString gName = graphs.first()->name();
            QString shortName = gName;
            if (shortName.size() > 14)
                shortName = shortName.left(13) + QChar(0x2026);
            d_btn_quick_add_graph->setText(tr("Add to \"%1\"").arg(shortName));
            d_btn_quick_add_graph->setToolTip(
                    tr("Add selected Y column(s) to graph \"%1\"").arg(gName));
        } else {
            d_btn_quick_add_graph->setText(tr("Add to Graph"));
            d_btn_quick_add_graph->setToolTip(tr("Add selected Y column(s) to a new graph"));
        }
    }

    auto columnRoleCode = [](Column *c) -> int {
        if (!c)
            return -1;
        const SciDAVis::PlotDesignation pd = c->plotDesignation();
        if (pd == SciDAVis::noDesignation) {
            const QVariant prop = c->property("_tg_label_role");
            if (prop.isValid())
                return prop.toBool() ? QuickRoleLabel : QuickRoleNone;
            if (c->columnMode() == SciDAVis::ColumnMode::Text)
                return QuickRoleLabel;
            return QuickRoleNone;
        }
        return int(pd);
    };

    int unifiedRole = -1;
    if (!cols.isEmpty()) {
        unifiedRole = columnRoleCode(cols.first());
        for (int i = 1; i < cols.size(); ++i) {
            if (columnRoleCode(cols.at(i)) != unifiedRole) {
                unifiedRole = -1;
                break;
            }
        }
    }

    auto setCheckedBlocked = [](QToolButton *b, bool on) {
        if (!b)
            return;
        QSignalBlocker sb(b);
        b->setChecked(on);
    };

    setCheckedBlocked(d_btn_role_x, unifiedRole == QuickRoleX);
    setCheckedBlocked(d_btn_role_y, unifiedRole == QuickRoleY);
    setCheckedBlocked(d_btn_role_yerr, unifiedRole == QuickRoleYErr);
    setCheckedBlocked(d_btn_role_xerr, unifiedRole == QuickRoleXErr);
    setCheckedBlocked(d_btn_role_z, unifiedRole == QuickRoleZ);
    setCheckedBlocked(d_btn_role_label, unifiedRole == QuickRoleLabel);
    setCheckedBlocked(d_btn_role_none, unifiedRole == QuickRoleNone);

    QToolButton *moreBtn = d_quick_bar->findChild<QToolButton *>(
            QStringLiteral("WorksheetMoreRoleBtn"));
    if (moreBtn) {
        const bool yErrFolded = (d_btn_role_yerr && d_btn_role_yerr->isHidden());
        const bool isSecondary = ((yErrFolded && unifiedRole == QuickRoleYErr)
                                  || unifiedRole == QuickRoleXErr || unifiedRole == QuickRoleZ
                                  || unifiedRole == QuickRoleLabel || unifiedRole == QuickRoleNone);
        setCheckedBlocked(moreBtn, isSecondary);

        const QString arrowSuffix = QString::fromUtf8(" \xE2\x96\xBE");
        QString moreText = tr("More") + arrowSuffix;
        if (yErrFolded && unifiedRole == QuickRoleYErr)
            moreText = tr("\xC2\xB1yErr") + arrowSuffix;
        else if (unifiedRole == QuickRoleXErr)
            moreText = tr("\xC2\xB1xErr") + arrowSuffix;
        else if (unifiedRole == QuickRoleZ)
            moreText = QStringLiteral("Z") + arrowSuffix;
        else if (unifiedRole == QuickRoleLabel)
            moreText = tr("Label") + arrowSuffix;
        else if (unifiedRole == QuickRoleNone)
            moreText = tr("Disregard") + arrowSuffix;
        if (moreBtn->text() != moreText)
            moreBtn->setText(moreText);

        if (QMenu *m = moreBtn->menu()) {
            for (QAction *act : m->actions()) {
                QSignalBlocker sb(act);
                act->setChecked(act->data().toInt() == unifiedRole);
            }
        }
    }

    updateWorksheetQuickBarMetrics(d_quick_bar, d_btn_role_x, d_btn_role_y, d_btn_role_yerr,
                                   moreBtn, d_btn_quick_plot_line, d_btn_quick_plot_lp,
                                   d_btn_quick_plot_scatter, d_btn_quick_add_graph,
                                   d_btn_quick_col_props, d_lbl_quick_fx);
}

void TableView::applyQuickColumnRole(int roleCode)
{
    if (!d_table || d_table->columnCount() == 0)
        return;

    QList<int> colIndices = selectedColumnIndices(false);
    if (colIndices.isEmpty() && d_view_widget && d_view_widget->selectionModel()) {
        const int curIdx = d_view_widget->selectionModel()->currentIndex().column();
        if (curIdx >= 0 && curIdx < d_table->columnCount())
            colIndices.append(curIdx);
    }
    if (colIndices.isEmpty())
        colIndices.append(0);

    d_table->beginMacro(tr("%1: set column plot designation").arg(d_table->name()));
    for (int ci : colIndices) {
        if (ci < 0 || ci >= d_table->columnCount())
            continue;
        Column *c = d_table->column(ci);
        if (!c)
            continue;
        if (roleCode == QuickRoleLabel) {
            c->setLabelRole(true);
            if (c->columnMode() != SciDAVis::ColumnMode::Text)
                future::Table::convertColumnToTextKeepingMixed(c);
            c->setPlotDesignation(SciDAVis::noDesignation);
        } else {
            c->setLabelRole(false);
            c->setPlotDesignation(static_cast<SciDAVis::PlotDesignation>(roleCode));
        }
    }
    d_table->endMacro();

    for (int ci : colIndices)
        autoExpandColumnWidthForHeader(ci, false);

    if (d_horizontal_header)
        d_horizontal_header->refresh();
    syncQuickBarState();
}

void TableView::applyQuickFormula()
{
    if (!d_table || !d_edit_quick_fx || d_table->columnCount() == 0)
        return;

    QList<int> targetCols = selectedColumnIndices(false);
    if (targetCols.isEmpty() && d_view_widget && d_view_widget->selectionModel()) {
        const int curIdx = d_view_widget->selectionModel()->currentIndex().column();
        if (curIdx >= 0 && curIdx < d_table->columnCount())
            targetCols.append(curIdx);
    }
    if (targetCols.isEmpty())
        targetCols.append(0);

    QString fx = d_edit_quick_fx->text().trimmed();
    if (fx.startsWith(QLatin1Char('=')))
        fx = fx.mid(1).trimmed();

    d_quick_fx_dirty = false;
    {
        QSignalBlocker sb(d_edit_quick_fx);
        d_edit_quick_fx->setText(fx);
    }
    if (ui.formula_box) {
        QSignalBlocker sb(ui.formula_box);
        ui.formula_box->setPlainText(fx);
    }

    const bool multiCol = (targetCols.size() > 1);
    if (multiCol)
        d_table->beginMacro(tr("%1: apply formula to column").arg(d_table->name()));

    ::Table *legacyTbl = qobject_cast<::Table *>(this);
    for (int colIdx : targetCols) {
        if (colIdx < 0 || colIdx >= d_table->columnCount())
            continue;
        if (legacyTbl) {
            legacyTbl->setCommand(colIdx, fx);
        } else if (Column *c = d_table->column(colIdx)) {
            if (fx.isEmpty())
                c->clearFormulas();
            else
                c->setFormula(Interval<int>(0, qMax(0, d_table->rowCount() - 1)), fx);
        }
    }

    if (multiCol)
        d_table->endMacro();

    if (d_horizontal_header)
        d_horizontal_header->refresh();
    syncQuickBarState();

    QStringList errorLines;
    for (int colIdx : targetCols) {
        if (Column *c = d_table->column(colIdx)) {
            const QString err = c->formulaError().trimmed();
            if (!err.isEmpty())
                errorLines << QStringLiteral("%1: %2").arg(c->name(), err);
        }
    }
    if (!errorLines.isEmpty()) {
        if (d_edit_quick_fx)
            d_edit_quick_fx->setFocus();
        const QString errText = errorLines.join(QLatin1Char('\n'));
        d_edit_quick_fx->setToolTip(errText);
        if (!d_edit_quick_fx->property("wsFormulaError").toBool()) {
            d_edit_quick_fx->setProperty("wsFormulaError", true);
            if (QStyle *st = d_edit_quick_fx->style()) {
                st->unpolish(d_edit_quick_fx);
                st->polish(d_edit_quick_fx);
            }
        }
        if (ApplicationWindow *app = findOwningAppWindow(this)) {
            if (QStatusBar *sb = app->statusBar())
                sb->showMessage(errorLines.join(QStringLiteral(" | ")), 8000);
        }
        if (!ApplicationWindow::isNonInteractiveContext(this)) {
            QToolTip::showText(d_edit_quick_fx->mapToGlobal(QPoint(0, d_edit_quick_fx->height())),
                               errText, d_edit_quick_fx);
        }
    } else if (d_edit_quick_fx->property("wsFormulaError").toBool()) {
        d_edit_quick_fx->setProperty("wsFormulaError", false);
        if (QStyle *st = d_edit_quick_fx->style()) {
            st->unpolish(d_edit_quick_fx);
            st->polish(d_edit_quick_fx);
        }
        d_edit_quick_fx->setToolTip(
                tr("Enter formula for selected column(s) and press Enter to recalculate"));
    }
    if (errorLines.isEmpty() && d_view_widget)
        d_view_widget->setFocus();
}

void TableView::cancelQuickFormula()
{
    d_quick_fx_dirty = false;
    if (d_edit_quick_fx) {
        Column *activeCol = nullptr;
        if (d_table && d_view_widget && d_view_widget->selectionModel()) {
            const int curIdx = d_view_widget->selectionModel()->currentIndex().column();
            if (curIdx >= 0 && curIdx < d_table->columnCount())
                activeCol = d_table->column(curIdx);
        }
        if (!activeCol && d_table && d_table->columnCount() > 0)
            activeCol = d_table->column(0);
        QString fxStr;
        if (activeCol) {
            const QList<Interval<int>> fIntervals = activeCol->formulaIntervals();
            for (const Interval<int> &iv : fIntervals) {
                const QString f = activeCol->formula(iv.start()).trimmed();
                if (!f.isEmpty()) {
                    fxStr = f;
                    break;
                }
            }
            if (fxStr.isEmpty())
                fxStr = activeCol->formula(0).trimmed();
        }
        {
            QSignalBlocker sb(d_edit_quick_fx);
            d_edit_quick_fx->setText(fxStr);
        }
        if (d_edit_quick_fx->property("wsFormulaError").toBool()) {
            d_edit_quick_fx->setProperty("wsFormulaError", false);
            if (QStyle *st = d_edit_quick_fx->style()) {
                st->unpolish(d_edit_quick_fx);
                st->polish(d_edit_quick_fx);
            }
        }
    }
    if (d_view_widget)
        d_view_widget->setFocus();
    syncQuickBarState();
}

void TableView::insertQuickFxSnippet(const QString &snippet, int selectStartInSnippet,
                                     int selectLen)
{
    if (!d_edit_quick_fx)
        return;
    const int selStart = d_edit_quick_fx->selectionStart();
    const int insPos = (selStart >= 0) ? selStart : d_edit_quick_fx->cursorPosition();
    d_edit_quick_fx->insert(snippet);
    d_quick_fx_dirty = true;
    if (selectStartInSnippet >= 0 && selectLen > 0)
        d_edit_quick_fx->setSelection(insPos + selectStartInSnippet, selectLen);
    d_edit_quick_fx->setFocus();
}

void TableView::updateCornerLabelsMinWidth()
{
    if (!d_view_widget || !d_view_widget->verticalHeader())
        return;
    QHeaderView *vh = d_view_widget->verticalHeader();
    if (d_horizontal_header && d_horizontal_header->areCommentsShown()) {
        QFont f = d_horizontal_header->font();
        const QFontMetrics fm(f);
        QFont bf = f;
        bf.setWeight(QFont::DemiBold);
        const QFontMetrics bfm(bf);
        int w = qMax(fm.horizontalAdvance(originLongNameHeaderLabel()),
                     fm.horizontalAdvance(TableCommentsHeaderView::tr("Units")));
        w = qMax(w, fm.horizontalAdvance(TableCommentsHeaderView::tr("Comments")));
        w = qMax(w, bfm.horizontalAdvance(QStringLiteral("F(x)=")));
        vh->setMinimumWidth(qMax(68, w + 14));
    } else {
        vh->setMinimumWidth(0);
    }
}

void TableView::ensureSubWindowActivationHook()
{
    if (d_mdi_hooked)
        return;
    ApplicationWindow *app = findOwningAppWindow(this);
    if (!app)
        return;
    d_mdi_hooked = true;
    connect(&app->d_workspace, &QMdiArea::subWindowActivated, this,
            [this](QMdiSubWindow *) { scheduleQuickBarSync(); });
}

QList<MultiLayer *> TableView::open2DGraphs(ApplicationWindow *app)
{
    QList<MultiLayer *> result;
    if (!app)
        return result;
    if (QMdiSubWindow *act = app->d_workspace.activeSubWindow()) {
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(act)) {
            if (ml->activeGraph() || ml->layer(1))
                result.append(ml);
        }
    }
    const QList<QMdiSubWindow *> hist =
            app->d_workspace.subWindowList(QMdiArea::ActivationHistoryOrder);
    for (int i = hist.size() - 1; i >= 0; --i) {
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(hist.at(i))) {
            if ((ml->activeGraph() || ml->layer(1)) && !result.contains(ml))
                result.append(ml);
        }
    }
    const QList<MyWidget *> wins = app->windowsList();
    for (int i = wins.size() - 1; i >= 0; --i) {
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(wins.at(i))) {
            if ((ml->activeGraph() || ml->layer(1)) && !result.contains(ml))
                result.append(ml);
        }
    }
    return result;
}

void TableView::addTableToGraphTarget(ApplicationWindow *app, ::Table *legacyTbl, TableView *view,
                                      MultiLayer *targetMl, bool rightY)
{
    if (!app || !legacyTbl || legacyTbl->numCols() <= 0)
        return;

    if (!targetMl) {
        for (QWidget *p = legacyTbl; p != nullptr; p = p->parentWidget()) {
            if (QMdiSubWindow *sub = qobject_cast<QMdiSubWindow *>(p)) {
                if (QMdiArea *mdi = sub->mdiArea())
                    mdi->setActiveSubWindow(sub);
                break;
            }
        }
        const int plotStyle = (app->defaultCurveStyle >= 0) ? app->defaultCurveStyle : Graph::LineSymbols;
        app->selectPlotType(plotStyle);
        return;
    }

    const QList<MultiLayer *> graphs = open2DGraphs(app);
    if (!rightY && !graphs.isEmpty() && targetMl == graphs.first()
        && legacyTbl->selectedRowCount(false) >= 2) {
        app->addTableSelectionToActiveOrRecentGraph(legacyTbl);
        return;
    }

    future::Table *ft = legacyTbl->d_future_table;
    if (!ft)
        return;

    QList<int> cols = view ? view->selectedColumnIndices(false) : QList<int>();
    bool hasDrawable = false;
    for (int c : cols) {
        if (Column *col = ft->column(c)) {
            const auto pd = col->plotDesignation();
            if (pd != SciDAVis::X) {
                hasDrawable = true;
                break;
            }
        }
    }
    if (!hasDrawable) {
        QList<int> yCols;
        for (int c = 0; c < ft->columnCount(); ++c) {
            if (Column *col = ft->column(c)) {
                const auto pd = col->plotDesignation();
                if (pd == SciDAVis::Y || pd == SciDAVis::yErr || pd == SciDAVis::xErr)
                    yCols.append(c);
            }
        }
        if (!yCols.isEmpty())
            cols = yCols;
    }
    const int curIdx = ft->currentColumn() ? ft->columnIndex(ft->currentColumn()) : -1;
    if (cols.isEmpty() && curIdx >= 0)
        cols.append(curIdx);

    const QByteArray payload = buildColumnMimePayload(ft, cols, curIdx);
    if (payload.isEmpty())
        return;

    QMimeData mimeData;
    mimeData.setData(QString::fromUtf8(MultiLayer::kColumnMimeType), payload);
    Graph *targetGraph = targetMl->activeGraph() ? targetMl->activeGraph() : targetMl->layer(1);
    app->handleColumnMimeDrop(&mimeData, targetMl, targetGraph,
                              rightY ? QwtPlot::yRight : QwtPlot::yLeft, false);
}

void TableView::populateAddToGraphMenu(QMenu *menu, ::Table *legacyTbl, TableView *view,
                                       bool includeDirectActions)
{
    if (!menu)
        return;
    if (!includeDirectActions)
        menu->clear();

    ApplicationWindow *app = findOwningAppWindow(view ? static_cast<QWidget *>(view) : legacyTbl);
    const QList<MultiLayer *> graphs = open2DGraphs(app);
    const bool hasCols = (legacyTbl && legacyTbl->numCols() > 0);
    QPointer<::Table> tblPtr(legacyTbl);
    QPointer<TableView> viewPtr(view);
    QPointer<ApplicationWindow> appPtr(app);

    if (includeDirectActions) {
        if (!graphs.isEmpty()) {
            QPointer<MultiLayer> recentMl(graphs.first());
            QAction *actLeft = menu->addAction(tr("Add to \"%1\"").arg(recentMl->name()));
            actLeft->setEnabled(hasCols);
            connect(actLeft, &QAction::triggered, menu, [appPtr, tblPtr, viewPtr, recentMl]() {
                if (appPtr && tblPtr && recentMl)
                    addTableToGraphTarget(appPtr, tblPtr, viewPtr, recentMl, false);
            });
            QAction *actRight =
                    menu->addAction(tr("Add to \"%1\" (Right Y)").arg(recentMl->name()));
            actRight->setEnabled(hasCols);
            connect(actRight, &QAction::triggered, menu, [appPtr, tblPtr, viewPtr, recentMl]() {
                if (appPtr && tblPtr && recentMl)
                    addTableToGraphTarget(appPtr, tblPtr, viewPtr, recentMl, true);
            });
        } else {
            QAction *actNew = menu->addAction(tr("Add to New Graph"));
            actNew->setEnabled(hasCols);
            connect(actNew, &QAction::triggered, menu, [appPtr, tblPtr, viewPtr]() {
                if (appPtr && tblPtr)
                    addTableToGraphTarget(appPtr, tblPtr, viewPtr, nullptr, false);
            });
        }

        if (graphs.size() > 1) {
            QMenu *sub = menu->addMenu(tr("Add to Specific Graph"));
            sub->setEnabled(hasCols);
            for (MultiLayer *ml : graphs) {
                QPointer<MultiLayer> mlPtr(ml);
                QMenu *gSub = sub->addMenu(ml->name());
                QAction *actL = gSub->addAction(tr("Left Y"));
                connect(actL, &QAction::triggered, sub, [appPtr, tblPtr, viewPtr, mlPtr]() {
                    if (appPtr && tblPtr && mlPtr)
                        addTableToGraphTarget(appPtr, tblPtr, viewPtr, mlPtr, false);
                });
                QAction *actR = gSub->addAction(tr("Right Y"));
                connect(actR, &QAction::triggered, sub, [appPtr, tblPtr, viewPtr, mlPtr]() {
                    if (appPtr && tblPtr && mlPtr)
                        addTableToGraphTarget(appPtr, tblPtr, viewPtr, mlPtr, true);
                });
            }
            sub->addSeparator();
            QAction *actNew = sub->addAction(tr("New Graph"));
            connect(actNew, &QAction::triggered, sub, [appPtr, tblPtr, viewPtr]() {
                if (appPtr && tblPtr)
                    addTableToGraphTarget(appPtr, tblPtr, viewPtr, nullptr, false);
            });
        }
        return;
    }

    for (MultiLayer *ml : graphs) {
        QPointer<MultiLayer> mlPtr(ml);
        QMenu *gSub = menu->addMenu(ml->name());
        gSub->setEnabled(hasCols);
        QAction *actL = gSub->addAction(tr("Left Y"));
        connect(actL, &QAction::triggered, menu, [appPtr, tblPtr, viewPtr, mlPtr]() {
            if (appPtr && tblPtr && mlPtr)
                addTableToGraphTarget(appPtr, tblPtr, viewPtr, mlPtr, false);
        });
        QAction *actR = gSub->addAction(tr("Right Y"));
        connect(actR, &QAction::triggered, menu, [appPtr, tblPtr, viewPtr, mlPtr]() {
            if (appPtr && tblPtr && mlPtr)
                addTableToGraphTarget(appPtr, tblPtr, viewPtr, mlPtr, true);
        });
    }
    if (!graphs.isEmpty())
        menu->addSeparator();
    QAction *actNew = menu->addAction(tr("New Graph"));
    actNew->setEnabled(hasCols);
    connect(actNew, &QAction::triggered, menu, [appPtr, tblPtr, viewPtr]() {
        if (appPtr && tblPtr)
            addTableToGraphTarget(appPtr, tblPtr, viewPtr, nullptr, false);
    });
}

void TableView::triggerQuickPlot(int curveStyle)
{
    ApplicationWindow *app = findOwningAppWindow(this);
    if (!app)
        return;

    for (QWidget *p = this; p != nullptr; p = p->parentWidget()) {
        if (QMdiSubWindow *sub = qobject_cast<QMdiSubWindow *>(p)) {
            if (QMdiArea *mdi = sub->mdiArea())
                mdi->setActiveSubWindow(sub);
            break;
        }
    }

    app->selectPlotType(curveStyle);
}

void TableView::triggerQuickAddToGraph()
{
    ApplicationWindow *app = findOwningAppWindow(this);
    if (!app)
        return;

    ::Table *legacyTbl = qobject_cast<::Table *>(this);
    if (!legacyTbl)
        return;

    app->addTableSelectionToActiveOrRecentGraph(legacyTbl);
}

/* ================== TableViewWidget ================ */

void TableViewWidget::selectAll()
{
    // the original QTableView::selectAll() toggles all cells which is strange behavior IMHO - thzs
    QItemSelectionModel *sel_model = selectionModel();
    QItemSelection sel(
            model()->index(0, 0, QModelIndex()),
            model()->index(model()->rowCount() - 1, model()->columnCount() - 1, QModelIndex()));
    sel_model->select(sel, QItemSelectionModel::Select);
}

void TableViewWidget::setGeometryUpdatesDeferred(bool deferred)
{
    d_defer_geometries = deferred;
    if (!deferred && d_geometries_pending) {
        d_geometries_pending = false;
        updateGeometries();
    }
}

void TableViewWidget::updateGeometries()
{
    // Qt relayouts the headers after every inserted column (columnCountChanged), measuring up to
    // 200 header sections each time; a table growing by thousands of columns does it once.
    if (d_defer_geometries) {
        d_geometries_pending = true;
        return;
    }
    QTableView::updateGeometries();
}

void TableView::beginBulkColumnChange()
{
    if (d_bulk_column_change++ == 0 && d_view_widget)
        d_view_widget->setGeometryUpdatesDeferred(true);
}

void TableView::endBulkColumnChange()
{
    if (d_bulk_column_change <= 0)
        return;
    if (--d_bulk_column_change == 0 && d_view_widget)
        d_view_widget->setGeometryUpdatesDeferred(false);
}

void TableViewWidget::updateHeaderGeometry(Qt::Orientation o, int first, int last)
{
    Q_UNUSED(first)
    Q_UNUSED(last)
    if (o != Qt::Horizontal)
        return;
    // The double header does this in its refresh(), merged over all header changes of one event
    // loop pass and without the stretch toggle, which resizes the last column.
    if (auto *doubleHeader = qobject_cast<TableDoubleHeaderView *>(horizontalHeader())) {
        doubleHeader->scheduleRefresh();
        return;
    }
    horizontalHeader()->setStretchLastSection(
            true); // ugly hack (flaw in Qt? Does anyone know a better way?)
    horizontalHeader()->updateGeometry();
    horizontalHeader()->setStretchLastSection(false); // ugly hack part 2
}

void TableViewWidget::keyPressEvent(QKeyEvent *event)
{
    const Qt::KeyboardModifiers mods = event->modifiers();
    const int key = event->key();
    if (!(mods & Qt::ShiftModifier)
        && (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Left || key == Qt::Key_Right
            || key == Qt::Key_Home || key == Qt::Key_End || key == Qt::Key_PageUp
            || key == Qt::Key_PageDown)) {
        d_shift_anchor = QModelIndex();
    }

    if ((mods & Qt::ControlModifier) && !(mods & (Qt::AltModifier | Qt::MetaModifier))
        && (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Left
            || key == Qt::Key_Right)) {
        QAbstractItemModel *mdl = model();
        QItemSelectionModel *selMdl = selectionModel();
        const QModelIndex cur = currentIndex();
        const int rows = mdl ? mdl->rowCount() : 0;
        const int cols = mdl ? mdl->columnCount() : 0;
        if (mdl && selMdl && cur.isValid() && rows > 0 && cols > 0) {
            const int dr = (key == Qt::Key_Up) ? -1 : ((key == Qt::Key_Down) ? 1 : 0);
            const int dc = (key == Qt::Key_Left) ? -1 : ((key == Qt::Key_Right) ? 1 : 0);
            TableModel *tm = qobject_cast<TableModel *>(mdl);

            auto isCellNonEmpty = [&](int r, int c) -> bool {
                if (tm) {
                    Column *colObj = tm->column(c);
                    if (!colObj || colObj->isInvalid(r))
                        return false;
                    if (colObj->columnMode() == SciDAVis::ColumnMode::Text)
                        return !colObj->textAt(r).isEmpty();
                    return true;
                }
                return !mdl->data(mdl->index(r, c), Qt::DisplayRole).toString().isEmpty();
            };

            auto nextVisibleStep = [&](int r, int c, int &nr, int &nc) -> bool {
                nr = r + dr;
                nc = c + dc;
                while (dc != 0 && nc >= 0 && nc < cols && isColumnHidden(nc))
                    nc += dc;
                return (nr >= 0 && nr < rows && nc >= 0 && nc < cols);
            };

            int tr = cur.row();
            int tc = cur.column();
            int nr = tr, nc = tc;
            if (nextVisibleStep(tr, tc, nr, nc)) {
                const bool curFilled = isCellNonEmpty(tr, tc);
                const bool nextFilled = isCellNonEmpty(nr, nc);
                if (curFilled && nextFilled) {
                    tr = nr;
                    tc = nc;
                    while (nextVisibleStep(tr, tc, nr, nc) && isCellNonEmpty(nr, nc)) {
                        tr = nr;
                        tc = nc;
                    }
                } else {
                    tr = nr;
                    tc = nc;
                    while (!isCellNonEmpty(tr, tc) && nextVisibleStep(tr, tc, nr, nc)) {
                        tr = nr;
                        tc = nc;
                    }
                }
            }

            const QModelIndex target = mdl->index(tr, tc);
            if (mods & Qt::ShiftModifier) {
                if (!d_shift_anchor.isValid() || d_shift_anchor.model() != mdl)
                    d_shift_anchor = cur;
                const QModelIndex anchor(d_shift_anchor);
                const int r0 = qMin(anchor.row(), target.row());
                const int r1 = qMax(anchor.row(), target.row());
                const int c0 = qMin(anchor.column(), target.column());
                const int c1 = qMax(anchor.column(), target.column());
                QItemSelection rectSel(mdl->index(r0, c0), mdl->index(r1, c1));
                selMdl->select(rectSel, QItemSelectionModel::ClearAndSelect);
                selMdl->setCurrentIndex(target, QItemSelectionModel::NoUpdate);
            } else {
                selMdl->setCurrentIndex(target, QItemSelectionModel::ClearAndSelect);
            }
            scrollTo(target, QAbstractItemView::EnsureVisible);
            event->accept();
            return;
        }
    }

    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (!(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            if (mods & Qt::ShiftModifier) {
                const QModelIndex idx = currentIndex();
                if (idx.isValid() && idx.row() > 0)
                    setCurrentIndex(idx.sibling(idx.row() - 1, idx.column()));
                event->accept();
                return;
            }
            emit advanceCell();
            event->accept();
            return;
        }
    }
    QTableView::keyPressEvent(event);
}
