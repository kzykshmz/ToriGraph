/***************************************************************************
    File                 : ole_test_suites_206.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 206 (#757 #1, #758 #1):
                           1) Live JA <-> EN switch refreshes QMenu cached geometry
                              and font across OriginMenu_Column, OriginMenu_Worksheet,
                              their submenus, and classic/torigraph project menus
                              (no clipped shortcuts or submenu arrows).
                           2) MatrixView sets focusProxy to d_view_widget and clean
                              spinboxes/editors in MatrixControlTabs forward
                              Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y ShortcutOverride to
                              global Undo/Redo while preserving local edit Undo/Redo.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "GuiEventRecorder.h"
#include "Matrix.h"
#include "Table.h"
#include "future/matrix/MatrixView.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/future_Table.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QSpinBox>
#include <QTextEdit>

#include <cmath>
#include <iostream>

namespace {

int g206Failures = 0;

#define CHECK206(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 206 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g206Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump206(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppWinGuard206
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard206(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->setHeadlessMode(true);
            w->setAttribute(Qt::WA_DontShowOnScreen, true);
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1280, 860);
            w->show();
            QApplication::setActiveWindow(w);
            pump206(50);
        }
    }
    ~AppWinGuard206()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
            w = nullptr;
        }
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
};

void checkMenuSizeSynced206(QMenu *menu, const char *label)
{
    CHECK206(menu != nullptr, label << ": menu is null");
    if (!menu)
        return;
    const QSize sh = menu->sizeHint();
    const QSize sz = menu->size();
    const QPixmap pix = menu->grab();
    CHECK206(sh.isValid() && sh.width() > 40 && sh.height() > 20,
             label << ": invalid sizeHint " << sh.width() << "x" << sh.height());
    CHECK206(sz == sh,
             label << ": menu size " << sz.width() << "x" << sz.height()
                   << " != sizeHint " << sh.width() << "x" << sh.height());
    CHECK206(pix.size() == sh,
             label << ": grab size " << pix.width() << "x" << pix.height()
                   << " != sizeHint " << sh.width() << "x" << sh.height());
    const QRect r = menu->rect();
    for (QAction *act : menu->actions()) {
        if (!act || !act->isVisible() || act->isSeparator())
            continue;
        const QRect ar = menu->actionGeometry(act);
        CHECK206(!ar.isNull() && ar.right() <= r.right(),
                 label << ": action '" << act->text().toStdString() << "' rect right "
                       << ar.right() << " > menu right " << r.right());
        if (QMenu *sub = act->menu()) {
            const QSize subSh = sub->sizeHint();
            const QSize subSz = sub->size();
            CHECK206(subSz == subSh,
                     label << " submenu '" << sub->title().toStdString() << "': size "
                           << subSz.width() << "x" << subSz.height()
                           << " != sizeHint " << subSh.width() << "x" << subSh.height());
        }
    }
}

bool replayKey206(ApplicationWindow *app, QWidget *target, int qtKey,
                  Qt::KeyboardModifiers mods, const QString &text = QString())
{
    if (!app || !target)
        return false;
    QApplication::setActiveWindow(app);
    target->setFocus(Qt::OtherFocusReason);
    pump206(25);
    const QJsonObject descPress = GuiEventRecorder::describeWidget(target, app);
    const QJsonObject descRelease = GuiEventRecorder::describeWidget(app, app);
    QJsonArray modsArr;
    if (mods & Qt::ControlModifier)
        modsArr.append(QStringLiteral("ctrl"));
    if (mods & Qt::ShiftModifier)
        modsArr.append(QStringLiteral("shift"));
    if (mods & Qt::AltModifier)
        modsArr.append(QStringLiteral("alt"));
    QJsonArray events;
    for (const QString &tp : { QStringLiteral("key_press"), QStringLiteral("key_release") }) {
        QJsonObject ev;
        ev[QStringLiteral("t")] = (tp == QLatin1String("key_press")) ? 0.0 : 2.0;
        ev[QStringLiteral("type")] = tp;
        ev[QStringLiteral("target")] = (tp == QLatin1String("key_press")) ? descPress : descRelease;
        ev[QStringLiteral("key")] = qtKey;
        ev[QStringLiteral("text")] = (tp == QLatin1String("key_press")) ? text : QString();
        ev[QStringLiteral("mods")] = modsArr;
        ev[QStringLiteral("autorepeat")] = false;
        ev[QStringLiteral("count")] = 1;
        events.append(ev);
    }
    QJsonObject rec;
    rec[QStringLiteral("format")] = QStringLiteral("torigraph-gui-recording");
    rec[QStringLiteral("version")] = 1;
    rec[QStringLiteral("events")] = events;

    GuiReplayOptions opt;
    opt.speed = 0.0;
    opt.settleMs = 40;
    opt.shortcuts = true;
    const GuiReplayResult res = GuiEventRecorder::replay(app, rec, opt);
    pump206(45);
    return res.ok;
}

void runPart1MenuGeometryI18n206()
{
    // Reference fresh EN Origin-mode sizes
    QSize freshEnColSize;
    QSize freshEnWsSize;
    {
        AppWinGuard206 freshApp(new ApplicationWindow());
        ApplicationWindow *fw = freshApp.w;
        CHECK206(fw != nullptr, "206.1: fresh EN ApplicationWindow created");
        if (!fw)
            return;
        fw->switchToEnglish();
        fw->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
        Table *ft = fw->newTable(QStringLiteral("Book1"), 4, 2);
        CHECK206(ft != nullptr, "206.1: fresh EN Book1 created");
        fw->activateSubWindow(ft);
        pump206(50);

        QMenu *fCol = fw->findChild<QMenu *>(QStringLiteral("OriginMenu_Column"));
        QMenu *fWs = fw->findChild<QMenu *>(QStringLiteral("OriginMenu_Worksheet"));
        checkMenuSizeSynced206(fCol, "fresh-EN OriginMenu_Column");
        checkMenuSizeSynced206(fWs, "fresh-EN OriginMenu_Worksheet");
        if (fCol)
            freshEnColSize = fCol->size();
        if (fWs)
            freshEnWsSize = fWs->size();
    }

    // Live JA -> EN -> JA in gui_1_0_0 (origin) mode
    {
        AppWinGuard206 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK206(w != nullptr, "206.1: live ApplicationWindow created");
        if (!w)
            return;

        w->switchToJapanese();
        w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
        Table *t = w->newTable(QStringLiteral("Book1"), 4, 2);
        CHECK206(t != nullptr, "206.1: JA Book1 created");
        w->activateSubWindow(t);
        pump206(50);

        QMenu *colMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Column"));
        QMenu *wsMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Worksheet"));
        checkMenuSizeSynced206(colMenu, "JA-before OriginMenu_Column");
        checkMenuSizeSynced206(wsMenu, "JA-before OriginMenu_Worksheet");
        const QSize jaColSize = colMenu ? colMenu->size() : QSize();
        const QSize jaWsSize = wsMenu ? wsMenu->size() : QSize();

        w->switchToEnglish();
        pump206(50);

        checkMenuSizeSynced206(colMenu, "EN-live OriginMenu_Column");
        checkMenuSizeSynced206(wsMenu, "EN-live OriginMenu_Worksheet");
        if (colMenu && freshEnColSize.isValid()) {
            CHECK206(colMenu->width() >= freshEnColSize.width() - 2
                             && colMenu->width() > jaColSize.width(),
                     "EN-live OriginMenu_Column width=" << colMenu->width()
                                                        << " expected ~" << freshEnColSize.width()
                                                        << " (> JA " << jaColSize.width() << ")");
        }
        if (wsMenu && freshEnWsSize.isValid()) {
            CHECK206(wsMenu->width() >= freshEnWsSize.width() - 2
                             && wsMenu->width() > jaWsSize.width(),
                     "EN-live OriginMenu_Worksheet width=" << wsMenu->width()
                                                           << " expected ~" << freshEnWsSize.width()
                                                           << " (> JA " << jaWsSize.width() << ")");
        }

        // Also check all visible Origin menuBar menus after JA -> EN
        if (QMenuBar *mb = w->menuBar()) {
            for (QAction *a : mb->actions()) {
                if (a && a->isVisible() && a->menu())
                    checkMenuSizeSynced206(a->menu(), "EN-live OriginMenuBar");
            }
        }

        w->switchToJapanese();
        pump206(50);
        checkMenuSizeSynced206(colMenu, "JA-back OriginMenu_Column");
        checkMenuSizeSynced206(wsMenu, "JA-back OriginMenu_Worksheet");
        if (colMenu) {
            CHECK206(colMenu->width() <= jaColSize.width() + 2,
                     "JA-back OriginMenu_Column did not shrink back: " << colMenu->width()
                                                                       << " vs "
                                                                       << jaColSize.width());
        }
        if (wsMenu) {
            CHECK206(wsMenu->width() <= jaWsSize.width() + 2,
                     "JA-back OriginMenu_Worksheet did not shrink back: " << wsMenu->width()
                                                                          << " vs "
                                                                          << jaWsSize.width());
        }

        // Switch to torigraph (ribbon) mode and verify JA -> EN -> JA project menus
        w->setUiStyleByName(QStringLiteral("ribbon"), false);
        w->activateSubWindow(t);
        pump206(50);
        if (QMenuBar *mb = w->menuBar()) {
            for (QAction *a : mb->actions()) {
                if (a && a->isVisible() && a->menu())
                    checkMenuSizeSynced206(a->menu(), "JA-ribbon MenuBar");
            }
        }
        w->switchToEnglish();
        pump206(50);
        if (QMenuBar *mb = w->menuBar()) {
            for (QAction *a : mb->actions()) {
                if (a && a->isVisible() && a->menu())
                    checkMenuSizeSynced206(a->menu(), "EN-ribbon MenuBar");
            }
        }
        w->switchToJapanese();
        pump206(50);
        if (QMenuBar *mb = w->menuBar()) {
            for (QAction *a : mb->actions()) {
                if (a && a->isVisible() && a->menu())
                    checkMenuSizeSynced206(a->menu(), "JA-back-ribbon MenuBar");
            }
        }
    }
}

void runPart2MatrixSpinUndo206()
{
    for (const QString &style : { QStringLiteral("gui_1_0_0"), QStringLiteral("ribbon") }) {
        const bool isOrigin = (style == QLatin1String("gui_1_0_0"));
        const int redoKey = isOrigin ? Qt::Key_Z : Qt::Key_Y;
        const Qt::KeyboardModifiers redoMods =
                isOrigin ? (Qt::ControlModifier | Qt::ShiftModifier) : Qt::ControlModifier;

        AppWinGuard206 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK206(w != nullptr, "206.2: ApplicationWindow created (" << style.toStdString() << ")");
        if (!w)
            continue;

        w->switchToEnglish();
        w->setUiStyleByName(style, false);
        pump206(50);

        Matrix *m = w->newMatrix(QStringLiteral("M1"), 2, 2);
        CHECK206(m != nullptr, "206.2: Matrix M1 created");
        if (!m)
            continue;
        m->setCell(0, 0, 1.0);
        m->setCell(0, 1, 2.0);
        m->setCell(1, 0, 3.0);
        m->setCell(1, 1, 4.0);
        m->setCell(0, 0, 9.0);
        w->activateSubWindow(m);
        pump206(50);

        auto *grid = m->findChild<MatrixViewWidget *>();
        CHECK206(grid != nullptr, "206.2: MatrixViewWidget found");
        CHECK206(m->focusProxy() == grid,
                 "206.2: MatrixView focusProxy must be d_view_widget (" << style.toStdString()
                                                                       << ")");
        QApplication::setActiveWindow(w);
        m->setFocus(Qt::OtherFocusReason);
        pump206(25);
        CHECK206(QApplication::focusWidget() == grid,
                 "206.2: focusing MatrixView must land on MatrixViewWidget ("
                         << style.toStdString() << ", state=" << oleTestKeyboardStateText() << ")");

        for (const QString &spinName :
             { QStringLiteral("first_col_spinbox"), QStringLiteral("last_col_spinbox"),
               QStringLiteral("first_row_spinbox"), QStringLiteral("last_row_spinbox") }) {
            auto *sb = m->findChild<QDoubleSpinBox *>(spinName);
            CHECK206(sb != nullptr, "206.2: found " << spinName.toStdString());
            if (!sb)
                continue;
            QLineEdit *le = sb->findChild<QLineEdit *>();
            CHECK206(le != nullptr, "206.2: internal QLineEdit for " << spinName.toStdString());
            if (!le)
                continue;

            QApplication::setActiveWindow(w);
            sb->setFocus(Qt::OtherFocusReason);
            pump206(25);
            CHECK206(QApplication::focusWidget() == le || sb->hasFocus(),
                     "206.2: focusWidget is QLineEdit of " << spinName.toStdString()
                                                           << " (" << oleTestKeyboardStateText()
                                                           << ")");
            CHECK206(!le->isUndoAvailable() && !le->isRedoAvailable(),
                     "206.2: spinbox starts clean (" << spinName.toStdString() << ")");

            // Clean spinbox Ctrl+Z -> global Undo (9.0 -> 1.0)
            CHECK206(replayKey206(w, le, Qt::Key_Z, Qt::ControlModifier),
                     "206.2: Ctrl+Z replay ok on " << spinName.toStdString());
            CHECK206(std::abs(m->cell(0, 0) - 1.0) < 1e-9,
                     "206.2 (" << style.toStdString() << ", " << spinName.toStdString()
                               << "): Ctrl+Z expected M1[0][0]==1.0, got " << m->cell(0, 0));

            // Clean spinbox Redo (Ctrl+Shift+Z or Ctrl+Y) -> global Redo (1.0 -> 9.0)
            sb->setFocus(Qt::OtherFocusReason);
            pump206(20);
            CHECK206(replayKey206(w, le, redoKey, redoMods),
                     "206.2: Redo replay ok on " << spinName.toStdString());
            CHECK206(std::abs(m->cell(0, 0) - 9.0) < 1e-9,
                     "206.2 (" << style.toStdString() << ", " << spinName.toStdString()
                               << "): Redo expected M1[0][0]==9.0, got " << m->cell(0, 0));
        }

        // Local-first spinbox text edit Undo/Redo before global fallback
        auto *firstColSb = m->findChild<QDoubleSpinBox *>(QStringLiteral("first_col_spinbox"));
        QLineEdit *firstColLe = firstColSb ? firstColSb->findChild<QLineEdit *>() : nullptr;
        CHECK206(firstColLe != nullptr, "206.2: first_col_spinbox QLineEdit for local edit test");
        if (firstColLe) {
            firstColSb->setFocus(Qt::OtherFocusReason);
            pump206(20);
            const QString origText = firstColLe->text();
            firstColLe->setSelection(origText.size(), 0);
            CHECK206(replayKey206(w, firstColLe, Qt::Key_7, Qt::NoModifier, QStringLiteral("7")),
                     "206.2: typed '7' into first_col_spinbox");
            CHECK206(firstColLe->isUndoAvailable() && firstColLe->text() != origText,
                     "206.2: local text edit recorded in spinbox");

            // 1st Ctrl+Z undoes local '7' only (M1[0][0] stays 9.0)
            CHECK206(replayKey206(w, firstColLe, Qt::Key_Z, Qt::ControlModifier),
                     "206.2: 1st Ctrl+Z replay ok");
            CHECK206(firstColLe->text() == origText,
                     "206.2: 1st Ctrl+Z restored spinbox text '" << origText.toStdString()
                                                                 << "', got '"
                                                                 << firstColLe->text().toStdString()
                                                                 << "'");
            CHECK206(std::abs(m->cell(0, 0) - 9.0) < 1e-9,
                     "206.2: 1st Ctrl+Z kept M1[0][0]==9.0, got " << m->cell(0, 0));

            // Local Redo restores '7' before global Redo
            CHECK206(firstColLe->isRedoAvailable(),
                     "206.2: local redo available after local undo");
            CHECK206(replayKey206(w, firstColLe, redoKey, redoMods),
                     "206.2: local Redo replay ok");
            CHECK206(firstColLe->text() != origText,
                     "206.2: local Redo restored edited spinbox text");
            CHECK206(std::abs(m->cell(0, 0) - 9.0) < 1e-9,
                     "206.2: local Redo kept M1[0][0]==9.0");

            // Undo local edit again, then 2nd Ctrl+Z falls through to global Undo (9.0 -> 1.0)
            CHECK206(replayKey206(w, firstColLe, Qt::Key_Z, Qt::ControlModifier),
                     "206.2: undo local edit again");
            CHECK206(!firstColLe->isUndoAvailable(),
                     "206.2: spinbox clean after local undo");
            CHECK206(replayKey206(w, firstColLe, Qt::Key_Z, Qt::ControlModifier),
                     "206.2: 2nd Ctrl+Z global fallback ok");
            CHECK206(std::abs(m->cell(0, 0) - 1.0) < 1e-9,
                     "206.2: 2nd Ctrl+Z global fallback expected M1[0][0]==1.0, got "
                             << m->cell(0, 0));
        }
    }
}

} // namespace

int runSuite206R12MenuGeometryAndMatrixSpinUndoFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 206: R12 QMenu Geometry I18n & MatrixView Spinbox Undo/Focus ===\n";
    g206Failures = 0;

    runPart1MenuGeometryI18n206();
    runPart2MatrixSpinUndo206();

    return g206Failures == 0 ? 0 : 1;
}
