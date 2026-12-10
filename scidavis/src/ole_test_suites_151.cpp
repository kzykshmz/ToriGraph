#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ConfigDialog.h"
#include "Folder.h"
#include "Graph.h"
#include "GraphInspectorDock.h"
#include "I18nJapanese.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Note.h"
#include "OriginStyleUiManager.h"
#include "Table.h"
#include "Workbook.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "future/core/AbstractAspect.h"
#include "future/core/column/Column.h"
#include "future/lib/XmlStreamReader.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QXmlStreamWriter>

#include <cmath>
#include <iostream>

#define CHECK151(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "Suite 151 FAIL: " << msg << std::endl;                                   \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

namespace {

static void pump151(int ms = 25)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}

struct AppWinGuard151
{
    ApplicationWindow *app = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppWinGuard151(ApplicationWindow *w)
        : app(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (app) {
            app->setHeadlessMode(true);
            app->applyUserSettings();
            app->confirmCloseTable = false;
            app->confirmCloseMatrix = false;
            app->confirmClosePlot2D = false;
            app->confirmClosePlot3D = false;
            app->confirmCloseFolder = false;
            app->confirmCloseNotes = false;
        }
    }
    ~AppWinGuard151()
    {
        if (app) {
            app->savedProject();
            app->setOleEmbeddedMode(true);
            delete app;
        }
        pump151();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

} // namespace

int runSuite151OriginGuiFixesWave2(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "=== Suite 151: OriginPro GUI Fixes Wave 2 (P1-P5) ===" << std::endl;

    // ---- 151a (P1): OriginPro 2021 Japanese terminology unification ----
    {
        using T = ToriGraphFullJapaneseTranslator;
        const auto ja = [](const char *u8) { return QString::fromUtf8(u8); };

        CHECK151(T::normalizeGlossary(QStringLiteral("Active Layer"), ja("現在のレイヤー"))
                         == ja("現在のレイヤ"),
                 "151a: レイヤー -> レイヤ");
        CHECK151(T::normalizeGlossary(QStringLiteral("Long Name"), ja("長い名前"))
                         == ja("ロングネーム"),
                 "151a: 長い名前 -> ロングネーム");
        CHECK151(T::normalizeGlossary(QStringLiteral("Add Reference Line"), ja("基準線を追加"))
                         == ja("参照線を追加"),
                 "151a: 基準線 -> 参照線");
        CHECK151(T::normalizeGlossary(QStringLiteral("Plot Details"), ja("プロット詳細"))
                         == ja("作図の詳細"),
                 "151a: プロット詳細 -> 作図の詳細");
        CHECK151(T::normalizeGlossary(QStringLiteral("Data Reader"), ja("データリーダー"))
                         == ja("データリーダ"),
                 "151a: データリーダー -> データリーダ");

        CHECK151(T::lookupJapanese(QStringLiteral("Long Name")) == ja("ロングネーム"),
                 "151a: Long Name -> ロングネーム");
        CHECK151(T::lookupJapanese(QStringLiteral("Plot Details")) == ja("作図の詳細"),
                 "151a: Plot Details -> 作図の詳細");
        CHECK151(T::lookupJapanese(QStringLiteral("Add/Remove Curve")) == ja("レイヤの内容"),
                 "151a: Add/Remove Curve -> レイヤの内容");
        CHECK151(T::lookupJapanese(QStringLiteral("Arrange Layers")) == ja("レイヤ管理"),
                 "151a: Arrange Layers -> レイヤ管理");
        CHECK151(T::lookupJapanese(QStringLiteral("Data Reader")) == ja("データリーダ"),
                 "151a: Data Reader -> データリーダ");
        CHECK151(T::lookupJapanese(QStringLiteral("Fit Wizard")) == ja("非線形曲線フィット"),
                 "151a: Fit Wizard -> 非線形曲線フィット");
        CHECK151(T::lookupJapanese(QStringLiteral("Set Column Values (F(x)=)"))
                         == ja("列値の設定"),
                 "151a: Set Column Values -> 列値の設定");
        CHECK151(T::lookupJapanese(QStringLiteral("Scripting Console")) == ja("コマンドウィンドウ"),
                 "151a: Scripting Console -> コマンドウィンドウ");
        CHECK151(T::lookupJapanese(QStringLiteral("Manage Dialog Themes"))
                         == ja("テーマオーガナイザ"),
                 "151a: Manage Dialog Themes -> テーマオーガナイザ");
        CHECK151(T::lookupJapanese(QStringLiteral("Preferences")) == ja("オプション"),
                 "151a: Preferences -> オプション");
        CHECK151(T::lookupJapanese(QStringLiteral("Graph Inspector"))
                         == ja("オブジェクトマネージャ"),
                 "151a: Graph Inspector -> オブジェクトマネージャ");

        ToriGraphFullJapaneseTranslator trObj;
        CHECK151(trObj.translate("OriginStyleUiManager", "F&ormat") == ja("書式(&O)"),
                 "151a: Origin F&ormat -> 書式(&O)");
        CHECK151(trObj.translate("OriginStyleUiManager", "P&references") == ja("環境設定(&R)"),
                 "151a: Origin P&references -> 環境設定(&R)");
    }

    // ---- 151b (P2): Origin default naming, Sheet1 unification, single tab bar, CSV Long Name ----
    {
        AppWinGuard151 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->switchToLanguage(QStringLiteral("ja"));
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump151();

        Table *t1 = w->newTable();
        CHECK151(t1 && t1->name() == QLatin1String("Book1"),
                 "151b: newTable name expected Book1, got "
                         << (t1 ? t1->name().toStdString() : "<null>"));
        CHECK151(t1->numCols() == 2 && t1->column(0)->name() == QLatin1String("A")
                         && t1->column(1)->name() == QLatin1String("B"),
                 "151b: default Origin columns must be A, B");
        t1->addCol();
        CHECK151(t1->numCols() == 3 && t1->column(2)->name() == QLatin1String("C"),
                 "151b: addCol must produce C, got " << t1->column(2)->name().toStdString());

        MultiLayer *g1 = w->newGraph();
        CHECK151(g1 && g1->name() == QLatin1String("Graph1"),
                 "151b: newGraph must be Graph1, got "
                         << (g1 ? g1->name().toStdString() : "<null>"));
        Matrix *m1 = w->newMatrix(4, 4);
        w->initMatrix(m1);
        CHECK151(m1 && m1->name() == QLatin1String("MBook1"),
                 "151b: newMatrix must be MBook1, got "
                         << (m1 ? m1->name().toStdString() : "<null>"));
        w->activateSubWindow(t1);
        pump151();
        Matrix *m2 = w->convertTableToMatrix();
        w->initMatrix(m2);
        CHECK151(m2 && m2->name() == QLatin1String("MBook2"),
                 "151b: convertTableToMatrix must be MBook2, got "
                         << (m2 ? m2->name().toStdString() : "<null>"));
        Note *n1 = w->newNote();
        CHECK151(n1 && n1->name() == QLatin1String("Notes1"),
                 "151b: newNote must be Notes1, got "
                         << (n1 ? n1->name().toStdString() : "<null>"));

        Folder *rootFolder = w->projectFolder();
        w->addFolder();
        CHECK151(rootFolder->subfolders().contains(QStringLiteral("Folder1")),
                 "151b: addFolder must create Folder1");
        w->changeFolder(rootFolder, true);
        w->addFolder();
        CHECK151(rootFolder->subfolders().contains(QStringLiteral("Folder2")),
                 "151b: second addFolder must create Folder2");
        w->changeFolder(rootFolder, true);

        // Consistency across tab button, Object Manager, Status Bar
        w->activateSubWindow(t1);
        pump151();
        QPushButton *tabBtn = t1->findChild<QPushButton *>(QStringLiteral("OriginSheetTabBtn"));
        CHECK151(tabBtn && tabBtn->text() == QLatin1String("Sheet1"),
                 "151b: OriginSheetTabBtn must show Sheet1");
        if (QLabel *stLbl = w->findChild<QLabel *>(QStringLiteral("OriginStatusTargetLabel"))) {
            CHECK151(stLbl->text() == QLatin1String("[Book1]Sheet1!"),
                     "151b: status bar must show [Book1]Sheet1!, got "
                             << stLbl->text().toStdString());
        }
        if (GraphInspectorDock *insp = w->graphInspectorDock()) {
            insp->refreshAll();
            pump151();
            if (QTreeWidget *tree = insp->objectTree()) {
                QTreeWidgetItem *bookIt = tree->topLevelItem(0);
                CHECK151(bookIt && bookIt->text(0) == QLatin1String("Book1")
                                 && bookIt->childCount() >= 1
                                 && bookIt->child(0)->text(0) == QLatin1String("Sheet1"),
                         "151b: Object Manager tree must show Book1 > Sheet1");
            }
        }

        // Clicking '+' must make 2-sheet book (Sheet1, Sheet2) and hide OriginSheetTabBar (1 row)
        if (QToolButton *addBtn =
                    t1->findChild<QToolButton *>(QStringLiteral("OriginSheetAddBtn"))) {
            addBtn->click();
            pump151(40);
            QWidget *origBar = t1->findChild<QWidget *>(QStringLiteral("OriginSheetTabBar"));
            CHECK151(!origBar || !origBar->isVisible(),
                     "151b: OriginSheetTabBar must stay hidden once converted to Workbook (no 2 rows)");
            WorkbookManager *wm = WorkbookManager::existing(w);
            CHECK151(wm && wm->sheets(QStringLiteral("Book1")).size() == 2,
                     "151b: Book1 must now have 2 sheets");
            const QList<Table *> shs = wm->sheets(QStringLiteral("Book1"));
            CHECK151(wm->sheetDisplayLabel(shs.at(0)) == QLatin1String("Sheet1")
                             && wm->sheetDisplayLabel(shs.at(1)) == QLatin1String("Sheet2"),
                     "151b: sheets must be labeled Sheet1 & Sheet2");
        }

        // CSV import: keeps A, B short names, puts header in Long Name, no redundant '1'
        QTemporaryDir dir151;
        CHECK151(dir151.isValid(), "151b: QTemporaryDir failed");
        const QString csvPath = dir151.filePath(QStringLiteral("sample151.csv"));
        {
            QFile f(csvPath);
            CHECK151(f.open(QIODevice::WriteOnly | QIODevice::Text), "151b: write CSV failed");
            QTextStream ts(&f);
            ts << "Strain,Stress (MPa)\n0.1,100\n0.2,200\n";
        }
        w->importASCII(QStringList{ csvPath }, ImportASCIIDialog::NewTables, QStringLiteral(","),
                       0, true, true, false, true, QLocale::c());
        pump151();
        Table *impTbl = w->table(QStringLiteral("sample151"));
        CHECK151(impTbl != nullptr, "151b: CSV import must create table 'sample151' without trailing 1");
        CHECK151(impTbl->numCols() == 2 && impTbl->column(0)->name() == QLatin1String("A")
                         && impTbl->column(1)->name() == QLatin1String("B"),
                 "151b: CSV import in Origin mode must keep short names A, B");
        CHECK151(impTbl->column(0)->longName() == QLatin1String("Strain")
                         && impTbl->column(1)->longName() == QLatin1String("Stress")
                         && impTbl->column(1)->units() == QLatin1String("MPa"),
                 "151b: CSV import must populate Long Name and Units");
        if (QPushButton *impTab =
                    impTbl->findChild<QPushButton *>(QStringLiteral("OriginSheetTabBtn"))) {
            CHECK151(impTab->text() == QLatin1String("sample151"),
                     "151b: CSV tab must show sample151, got " << impTab->text().toStdString());
        }

        // Switching back to ToriGraph mode uses A, B by default (A-01) while preserving 1, 2 on legacy 4-arg newTable
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        pump151();
        Table *tgTbl = w->newTable();
        CHECK151(tgTbl && tgTbl->column(0)->name() == QLatin1String("A")
                         && tgTbl->column(1)->name() == QLatin1String("B"),
                 "151b: ToriGraph mode newTable must default to A, B columns (A-01)");
        Table *tgLegacy = w->newTable(2, 2, QStringLiteral("Legacy151"), QStringLiteral("Legacy151"));
        CHECK151(tgLegacy && tgLegacy->column(0)->name() == QLatin1String("1")
                         && tgLegacy->column(1)->name() == QLatin1String("2"),
                 "151b: ToriGraph mode explicit 4-arg newTable must preserve numeric 1, 2 columns");
    }

    // ---- 151c (P3): Configurable default graph style preset & palette in ConfigDialog ----
    {
        AppWinGuard151 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        const QString savedPreset = MultiLayer::newGraphStylePresetId();
        const QString savedPal = Graph::defaultCurvePaletteName();

        QSettings &st = ApplicationWindow::getSettings();
        st.remove(QStringLiteral("/StylePresets/NewGraphPreset"));
        CHECK151(MultiLayer::newGraphStylePresetId() == QLatin1String("isij_85mm"),
                 "151c: unset preset default must be isij_85mm");

        ConfigDialog dlg(w);
        QComboBox *cbPreset = dlg.findChild<QComboBox *>(QStringLiteral("ConfigNewGraphStylePreset"));
        QComboBox *cbPal = dlg.findChild<QComboBox *>(QStringLiteral("ConfigDefaultCurvePalette"));
        CHECK151(cbPreset != nullptr && cbPal != nullptr,
                 "151c: ConfigNewGraphStylePreset / ConfigDefaultCurvePalette missing from ConfigDialog");
        const int slideIdx = cbPreset->findData(QStringLiteral("lab_slide_83mm"));
        const int origPalIdx = cbPal->findData(Graph::originClassicPaletteName());
        CHECK151(slideIdx >= 0 && origPalIdx >= 0,
                 "151c: expected preset/palette choices missing in ConfigDialog");
        cbPreset->setCurrentIndex(slideIdx);
        cbPal->setCurrentIndex(origPalIdx);
        dlg.apply();
        CHECK151(MultiLayer::newGraphStylePresetId() == QLatin1String("lab_slide_83mm"),
                 "151c: ConfigDialog did not persist newGraphStylePresetId");
        CHECK151(Graph::defaultCurvePaletteName() == Graph::originClassicPaletteName(),
                 "151c: ConfigDialog did not persist defaultCurvePaletteName");

        MultiLayer::setNewGraphStylePresetId(savedPreset);
        Graph::setDefaultCurvePaletteName(savedPal);
    }

    // ---- 151d (P4 / S-04 / A-32): Origin formula compatibility & legacy .sciprj log->ln migration ----
    {
        AppWinGuard151 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;

        // 1) log = log10, ln = natural log, log10 = decimal log
        Table *tf = w->newTable(QStringLiteral("Formula151"), 4, 8);
        for (int r = 0; r < 4; ++r) {
            tf->setCell(r, 0, double(r + 1)); // A = 1, 2, 3, 4
            tf->setCell(r, 1, double((r + 1) * 10)); // B = 10, 20, 30, 40
        }
        tf->setCommand(2, QStringLiteral("log(100) + ln(exp(1)) + log10(1000)"));
        CHECK151(tf->recalculate(2, false) && std::abs(tf->cell(0, 2) - 6.0) < 1e-9,
                 "151d: expected log(100)+ln(e)+log10(1000)=6, got " << tf->cell(0, 2));

        // 2) Legacy XML load (without formula_log_base) rewrites log( -> ln(, leaving log10( untouched;
        //    saving adds formula_log_base="10" so reloading does NOT rewrite log( again.
        {
            future::Table ftSrc(3, 2, QStringLiteral("Leg151"));
            ftSrc.column(0)->setValueAt(0, 1.0);
            ftSrc.column(0)->setValueAt(1, 10.0);
            ftSrc.column(0)->setValueAt(2, 100.0);
            ftSrc.column(1)->setFormula(Interval<int>(0, 2),
                                        QStringLiteral("log(col(1)) + log10(col(1))"));
            QString savedXml;
            {
                QXmlStreamWriter xw(&savedXml);
                ftSrc.save(&xw);
            }
            CHECK151(savedXml.contains(QLatin1String("formula_log_base=\"10\"")),
                     "151d: save must write formula_log_base=\"10\"");

            QString legacyXml = savedXml;
            legacyXml.remove(QStringLiteral(" formula_log_base=\"10\""));
            future::Table ftLegacy(0, 0, QStringLiteral("tmp"));
            XmlStreamReader xr(legacyXml);
            CHECK151(xr.readNextStartElement() && ftLegacy.load(&xr),
                     "151d: legacy XML load failed");
            const QString migrated = ftLegacy.column(1)->formula(0);
            CHECK151(migrated == QLatin1String("ln(col(1)) + log10(col(1))"),
                     "151d: legacy log->ln migration failed: " << migrated.toStdString());

            future::Table ftModern(0, 0, QStringLiteral("tmp2"));
            XmlStreamReader xr2(savedXml);
            CHECK151(xr2.readNextStartElement() && ftModern.load(&xr2),
                     "151d: modern XML reload failed");
            CHECK151(ftModern.column(1)->formula(0)
                             == QLatin1String("log(col(1)) + log10(col(1))"),
                     "151d: modern XML reload wrongly re-migrated log(: "
                             << ftModern.column(1)->formula(0).toStdString());
        }

        // 3) 1-arg aggregates (max, min, mean, total, stddev) + cumulative sum(col) + multi-arg max(A,B)
        tf->setCommand(3, QStringLiteral("max(col(2)) - min(col(2)) + mean(col(2)) + total(col(2))"));
        CHECK151(tf->recalculate(3, false) && std::abs(tf->cell(0, 3) - 155.0) < 1e-9,
                 "151d: aggregate mismatch (expected 155, got " << tf->cell(0, 3) << ")");
        tf->setCommand(4, QStringLiteral("stddev(col(2))"));
        const double expectedSd = std::sqrt(500.0 / 3.0);
        CHECK151(tf->recalculate(4, false) && std::abs(tf->cell(0, 4) - expectedSd) < 1e-9,
                 "151d: stddev mismatch");
        tf->setCommand(5, QStringLiteral("sum(col(2))"));
        CHECK151(tf->recalculate(5, false) && std::abs(tf->cell(0, 5) - 10.0) < 1e-9
                         && std::abs(tf->cell(1, 5) - 30.0) < 1e-9
                         && std::abs(tf->cell(2, 5) - 60.0) < 1e-9
                         && std::abs(tf->cell(3, 5) - 100.0) < 1e-9,
                 "151d: cumulative sum(col) mismatch");
        tf->setCommand(6, QStringLiteral("max(col(1), col(2))"));
        CHECK151(tf->recalculate(6, false) && std::abs(tf->cell(2, 6) - 30.0) < 1e-9,
                 "151d: multi-arg max(a, b) regressed");

        // 4) Cell(row, col), col(2)[i-1], bare column shorthand, undefined function error
        tf->setCommand(7, QStringLiteral("Cell(2, 1) + col(2)[i-1]"));
        CHECK151(tf->recalculate(7, false) && tf->column(7)->isInvalid(0)
                         && std::abs(tf->cell(1, 7) - 12.0) < 1e-9
                         && std::abs(tf->cell(2, 7) - 22.0) < 1e-9,
                 "151d: Cell(row,col) + col(2)[i-1] failed");

        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        Table *to = w->newTable();
        for (int r = 0; r < 3; ++r) {
            to->setCell(r, 0, double(r + 1)); // A = 1, 2, 3
            to->setCell(r, 1, double((r + 1) * 5)); // B = 5, 10, 15
        }
        to->addCol();
        to->addCol();
        to->setCommand(2, QStringLiteral("A*2 + B + cell(2, 1)"));
        CHECK151(to->recalculate(2, false) && std::abs(to->cell(0, 2) - 9.0) < 1e-9
                         && std::abs(to->cell(2, 2) - 23.0) < 1e-9,
                 "151d: bare column shorthand + Origin cell(row, col) failed");

        w->switchToLanguage(QStringLiteral("ja"));
        to->setCommand(3, QStringLiteral("foobar(1)"));
        CHECK151(!to->recalculate(3, false) && !to->column(3)->formulaError().isEmpty(),
                 "151d: undefined function foobar(1) must fail and populate columnFormulaError");
    }

    // ---- 151e (P5 / A-20): Origin-like toolbars & hidden-by-default ToriGraph toolbar ----
    {
        AppWinGuard151 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump151();

        QToolBar *tbStd = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Standard"));
        QToolBar *tbFmt = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Format"));
        QToolBar *tbTg = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_ToriGraph"));
        CHECK151(tbStd && tbFmt && tbTg, "151e: Origin toolbars missing");
        CHECK151(tbStd->findChild<QToolButton *>(QStringLiteral("OriginTbStd_SwitchUiBtn")) == nullptr,
                 "151e: Ribbon switch button must not live on Standard toolbar");
        CHECK151(tbFmt->findChild<QToolButton *>(QStringLiteral("OriginTbFmt_PresetIsijBtn")) == nullptr
                         && tbFmt->findChild<QToolButton *>(
                                    QStringLiteral("OriginTbFmt_PresetSlideBtn"))
                                 == nullptr,
                 "151e: ISIJ / Slide buttons must not live on Format toolbar");
        CHECK151(!tbTg->isVisible(), "151e: OriginToolbar_ToriGraph must be hidden by default");
        CHECK151(tbTg->findChild<QToolButton *>(QStringLiteral("OriginTbFmt_PresetIsijBtn")) != nullptr
                         && tbTg->findChild<QToolButton *>(
                                    QStringLiteral("OriginTbFmt_PresetSlideBtn"))
                                 != nullptr
                         && tbTg->findChild<QToolButton *>(QStringLiteral("OriginTbStd_SwitchUiBtn"))
                                 != nullptr,
                 "151e: OriginToolbar_ToriGraph must host ISIJ / Slide / Ribbon buttons");

        QMenu *tbMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Toolbars"));
        CHECK151(tbMenu && tbMenu->actions().contains(tbTg->toggleViewAction()),
                 "151e: OriginMenu_Toolbars must expose ToriGraph toolbar toggle");
    }

    std::cout << "Suite 151 PASSED" << std::endl;
    return 0;
}
