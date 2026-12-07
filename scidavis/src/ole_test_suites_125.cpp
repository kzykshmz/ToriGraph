#include "ole_test_common.h"
#include "GraphInspectorDock.h"
#include "ModernRibbonAndHud.h"
#include "ExportDialog.h"
#include "future/core/column/Column.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QLineEdit>
#include <QSpinBox>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <iostream>

namespace {
int failures125 = 0;
#define CHECK125(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 125: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures125;                                                                         \
        }                                                                                         \
    } while (0)

void pump125(int ms = 80)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

void captureMini125(GraphMiniToolbar *bar, const QString &name)
{
    const QString dir = QString::fromLocal8Bit(qgetenv("TORIGRAPH_UX_CAPTURE_DIR"));
    if (dir.isEmpty())
        return;
    QDir().mkpath(dir);
    QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
    CHECK125(!bar->isHidden(), "mini toolbar must be visible for the visual check");
    CHECK125(bar->grab().save(QDir(dir).filePath(name + QStringLiteral(".png"))),
             "failed to capture mini toolbar");
}

MultiLayer *graph125(ApplicationWindow *window, const QString &name)
{
    Table *table = window->newTable(name, 5, 2);
    if (!table)
        return nullptr;
    for (int row = 0; row < 5; ++row) {
        table->setCell(row, 0, row);
        table->setCell(row, 1, row * row);
    }
    return window->multilayerPlot(table, QStringList() << name + QStringLiteral("_2"),
                                 Graph::LineSymbols);
}

bool inputSize125(GraphMiniToolbar *bar, const char *slot, double size, bool accept = true)
{
    bool found = false;
    QTimer::singleShot(0, qApp, [&]() {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *dialog = qobject_cast<QInputDialog *>(widget)) {
                if (!dialog->isVisible())
                    continue;
                found = true;
                dialog->setDoubleValue(size);
                if (accept)
                    dialog->accept();
                else
                    dialog->reject();
                return;
            }
        }
    });
    const bool invoked = QMetaObject::invokeMethod(bar, slot, Qt::DirectConnection);
    pump125();
    return invoked && found;
}
} // namespace

int runSuite125EverydayFormatting(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 125: everyday formatting and progressive disclosure...\n";
    failures125 = 0;
    const QString isolatedIni = QString::fromLocal8Bit(qgetenv("TORIGRAPH_SETTINGS_INI"));
    CHECK125(!isolatedIni.isEmpty()
                     && MultiLayer::userStylePresetsFilePath()
                             == QFileInfo(isolatedIni).absoluteFilePath()
                                     + QStringLiteral(".graph_style_presets.json"),
             "test settings must isolate presets from the user's GUI configuration");
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    const bool previousMini = GraphMiniToolbar::isMiniToolbarEnabled();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    // Folding file options must not change persisted export semantics.
    {
        auto &settings = ApplicationWindow::getSettings();
        const QString bomKey = QStringLiteral("/General/ExportASCII/UTF8BOM");
        const QString unitsKey = QStringLiteral("/General/ExportASCII/LongNameUnits");
        const QVariant oldBom = settings.value(bomKey);
        const QVariant oldUnits = settings.value(unitsKey);
        const QStringList otherKeys = {QStringLiteral("/General/ExportASCII/Separator"),
                                       QStringLiteral("/General/ExportASCII/IncludeNames"),
                                       QStringLiteral("/General/ExportASCII/ExportSelection")};
        QMap<QString, QVariant> oldOptions;
        for (const QString &key : otherKeys)
            oldOptions.insert(key, settings.value(key));
        settings.setValue(bomKey, false);
        settings.setValue(unitsKey, true);
        ExportDialog dialog;
        dialog.setTableNames({QStringLiteral("Data")});
        dialog.setColumnSeparator(QStringLiteral(","));
        auto *toggle = dialog.findChild<QToolButton *>("ExportFileOptionsToggle");
        auto *body = dialog.findChild<QWidget *>("ExportFileOptionsBody");
        auto *bom = dialog.findChild<QCheckBox *>("ExportUtf8Bom");
        auto *units = dialog.findChild<QCheckBox *>("ExportLongNameUnits");
        CHECK125(toggle && body && bom && units, "export file options missing");
        if (toggle && body && bom && units) {
            dialog.show();
            dialog.activateWindow();
            pump125();
            bool reachedToggle = false;
            for (int i = 0; i < 20; ++i) {
                if (dialog.focusWidget() == toggle) {
                    reachedToggle = true;
                    break;
                }
                QKeyEvent tab(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
                QApplication::sendEvent(&dialog, &tab);
            }
            CHECK125(reachedToggle, "export details cannot be reached with Tab");
            CHECK125(body->isHidden() && !bom->isChecked() && units->isChecked(),
                     "folded export options lost remembered values");
            auto captureExport = [&](const QString &name) {
                const QString dir = QString::fromLocal8Bit(qgetenv("TORIGRAPH_UX_CAPTURE_DIR"));
                if (!dir.isEmpty()) {
                    QDir().mkpath(dir);
                    CHECK125(dialog.grab().save(QDir(dir).filePath(name)),
                             "failed to capture export dialog");
                }
            };
            captureExport(QStringLiteral("export-collapsed.png"));
            QKeyEvent spaceDown(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
            QKeyEvent spaceUp(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
            QApplication::sendEvent(toggle, &spaceDown);
            QApplication::sendEvent(toggle, &spaceUp);
            CHECK125(!body->isHidden(), "keyboard cannot expand export options");
            pump125();
            CHECK125(dialog.rect().contains(body->geometry()),
                     "expanded export options extend beyond the dialog");
            captureExport(QStringLiteral("export-expanded.png"));
            bom->setChecked(true);
            units->setChecked(false);
            toggle->click();
            bool emitted = false;
            QObject::connect(&dialog, &ExportDialog::exportTable, &dialog,
                             [&](const QString &table, const QString &sep, bool, bool) {
                emitted = table == QStringLiteral("Data") && sep == QStringLiteral(",");
            });
            QMetaObject::invokeMethod(&dialog, "accept", Qt::DirectConnection);
            CHECK125(emitted && settings.value(bomKey).toBool()
                             && !settings.value(unitsKey).toBool(),
                     "collapsed export changed separator or file options");
        }
        ExportDialog cancelled;
        if (auto *cb = cancelled.findChild<QCheckBox *>("ExportUtf8Bom"))
            cb->setChecked(false);
        cancelled.reject();
        CHECK125(settings.value(bomKey).toBool(), "cancel persisted file option edits");
        if (oldBom.isValid()) settings.setValue(bomKey, oldBom);
        else settings.remove(bomKey);
        if (oldUnits.isValid()) settings.setValue(unitsKey, oldUnits);
        else settings.remove(unitsKey);
        for (const QString &key : otherKeys) {
            if (oldOptions.value(key).isValid())
                settings.setValue(key, oldOptions.value(key));
            else
                settings.remove(key);
        }
    }

    {
        ImageExportDialog imageDialog;
        imageDialog.selectFile(QStringLiteral("figure 1.png"));
        imageDialog.show();
        pump125();
        auto *formatBox = imageDialog.findChild<QComboBox *>(QStringLiteral("fileTypeCombo"));
        CHECK125(formatBox, "image format combo missing");
        if (formatBox) {
            formatBox->setFocus();
            for (int i = 0; i < 2; ++i) {
                QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
                QApplication::sendEvent(formatBox, &down);
            }
        }
        CHECK125(imageDialog.selectedNameFilter() == QLatin1String("*.pdf")
                         && QFileInfo(imageDialog.selectedFiles().value(0)).fileName()
                                 == QLatin1String("figure 1.pdf"),
                 "choosing PDF left a PNG filename/output");
        auto *fileName = imageDialog.findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        CHECK125(fileName, "image export filename field missing");
        if (fileName) {
            fileName->setText(QStringLiteral("figure 1.TIFF"));
            CHECK125(imageDialog.selectedNameFilter() == QLatin1String("*.tif"),
                     "typed TIFF suffix did not update format options");
        }
        if (fileName)
            fileName->setText(QStringLiteral("sample.2026.12.06"));
        if (formatBox) {
            QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
            QApplication::sendEvent(formatBox, &down);
        }
        CHECK125(QFileInfo(imageDialog.selectedFiles().value(0)).fileName()
                         == QLatin1String("sample.2026.12.06"),
                 "format switch damaged a date-like filename");
        // Choosing the already selected entry again emits only activated(), not
        // currentIndexChanged(); QFileDialog still rewrites the last dotted part.
        if (formatBox) {
            const int idx = formatBox->currentIndex();
            QMetaObject::invokeMethod(formatBox, "activated", Qt::DirectConnection,
                                      Q_ARG(int, idx));
            QMetaObject::invokeMethod(formatBox, "activated", Qt::DirectConnection,
                                      Q_ARG(QString, formatBox->itemText(idx)));
        }
        CHECK125(fileName && fileName->text() == QLatin1String("sample.2026.12.06"),
                 "re-choosing the same format damaged a date-like filename");
        {
            // Same order as ApplicationWindow::exportAllGraphs: Directory mode drops the
            // filters, which are then set again so the format can still be chosen.
            const QStringList filters = imageDialog.nameFilters();
            imageDialog.setFileMode(QFileDialog::Directory);
            imageDialog.setNameFilters(filters);
        }
        CHECK125(formatBox && formatBox->isEnabled() && formatBox->count() > 1,
                 "batch export format list unavailable");
        if (fileName)
            fileName->setText(QStringLiteral("2026.12.07"));
        if (formatBox) {
            formatBox->setFocus();
            QKeyEvent up(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
            QApplication::sendEvent(formatBox, &up);
        }
        CHECK125(fileName && fileName->text() == QLatin1String("2026.12.07"),
                 "format switch renamed the batch export directory");
        imageDialog.reject();
    }

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    MultiLayer *page = graph125(window, QStringLiteral("Everyday125"));
    MultiLayer *other = graph125(window, QStringLiteral("Other125"));
    GraphInspectorDock *dock = window->graphInspectorDock();
    CHECK125(page && other && dock, "test graph or inspector missing");
    if (page && other && dock) {
        window->resize(1280, 850);
        window->show();
        window->activateSubWindow(page);
        page->show();
        dock->setTargetMultiLayer(page, true);
        dock->setCollapsedRail(false);
        dock->show();
        dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
        pump125();

        auto *titleSize = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorAxisTitleSize"));
        auto *tickSize = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorAxisTickSize"));
        auto *advanced = dock->findChild<QToolButton *>(QStringLiteral("InspectorAxisAdvanced"));
        auto *body = dock->findChild<QWidget *>(QStringLiteral("InspectorAxisAdvancedBody"));
        auto *major = dock->findChild<QSpinBox *>(QStringLiteral("InspectorMajorTickLengthSpin"));
        CHECK125(titleSize && tickSize && advanced && body && major, "axis controls missing");
        if (titleSize && tickSize && advanced && body && major) {
            CHECK125(!advanced->isChecked() && body->isHidden(), "advanced axis settings must start folded");
            CHECK125(!body->isAncestorOf(titleSize) && !body->isAncestorOf(tickSize),
                     "daily font controls must remain outside advanced settings");
            CHECK125(titleSize->isVisibleTo(dock) && tickSize->isVisibleTo(dock), "font controls not visible");
            const double oldSize = page->activeGraph()->axisTitleFont(QwtPlot::xBottom).pointSizeF();
            titleSize->setValue(oldSize + 3.5);
            pump125();
            CHECK125(std::fabs(page->activeGraph()->axisTitleFont(QwtPlot::xBottom).pointSizeF()
                               - oldSize - 3.5) < 0.01, "title size did not apply");
            page->undoStack()->undo();
            pump125();
            CHECK125(std::fabs(page->activeGraph()->axisTitleFont(QwtPlot::xBottom).pointSizeF()
                               - oldSize) < 0.01, "title size Undo failed");

            // Changing the axis label size changes only that text: the plot frame keeps its size
            // and place, and the tick numbers keep their size (with or without "all 4 axes").
            for (int lockAll = 0; lockAll < 2; ++lockAll) {
                if (auto *lock = dock->findChild<QCheckBox *>(
                            QStringLiteral("InspectorLockAllAxesFont")))
                    lock->setChecked(lockAll == 1);
                pump125();
                // Undo rebuilds the layers from a snapshot: look the frame up again each time.
                auto frameOf = [page]() {
                    QWidget *cv = page->activeGraph()->plotWidget()->canvas();
                    return QRect(cv->mapTo(page, QPoint(0, 0)), cv->size());
                };
                Graph *g = page->activeGraph();
                const QRect frameBefore = frameOf();
                double tickBefore[QwtPlot::axisCnt];
                for (int a = 0; a < QwtPlot::axisCnt; ++a)
                    tickBefore[a] = g->axisFont(a).pointSizeF();
                const double tickSpinBefore = tickSize->value();
                titleSize->setValue(oldSize + 6.0);
                pump125(250);
                const QRect frameAfter = frameOf();
                CHECK125(std::abs(frameAfter.width() - frameBefore.width()) <= 1
                                 && std::abs(frameAfter.height() - frameBefore.height()) <= 1,
                         "axis label size changed the plot frame size");
                CHECK125(std::abs(frameAfter.x() - frameBefore.x()) <= 1
                                 && std::abs(frameAfter.y() - frameBefore.y()) <= 1,
                         "axis label size moved the plot frame");
                for (int a = 0; a < QwtPlot::axisCnt; ++a)
                    CHECK125(std::fabs(g->axisFont(a).pointSizeF() - tickBefore[a]) < 0.01,
                             "axis label size changed the tick number size");
                CHECK125(std::fabs(tickSize->value() - tickSpinBefore) < 0.01,
                         "axis label size changed the tick size field");
                page->undoStack()->undo();
                pump125(250);
                CHECK125(frameOf() == frameBefore, "Undo did not restore the plot frame");

                // The tick number size keeps the frame too.
                tickSize->setValue(tickSpinBefore + 4.0);
                pump125(250);
                const QRect frameTick = frameOf();
                CHECK125(std::abs(frameTick.width() - frameBefore.width()) <= 1
                                 && std::abs(frameTick.height() - frameBefore.height()) <= 1
                                 && std::abs(frameTick.x() - frameBefore.x()) <= 1
                                 && std::abs(frameTick.y() - frameBefore.y()) <= 1,
                         "tick number size changed the plot frame");
                page->undoStack()->undo();
                pump125(250);
                CHECK125(frameOf() == frameBefore, "Undo of the tick size did not restore the frame");
            }
            advanced->click();
            pump125();
            CHECK125(!body->isHidden() && major->isVisibleTo(dock), "expanded settings are inaccessible");
            const int oldMajor = page->activeGraph()->majorTickLength();
            major->setValue(oldMajor + 3);
            pump125();
            CHECK125(page->activeGraph()->majorTickLength() == oldMajor + 3, "expanded tick edit failed");
            page->undoStack()->undo();
            pump125();
            CHECK125(page->activeGraph()->majorTickLength() == oldMajor, "expanded tick Undo failed");
            other->activeGraph()->changeTicksLength(2, 19);
            window->activateSubWindow(other);
            dock->setTargetMultiLayer(other, true);
            pump125();
            CHECK125(major->value() == 19, "expanded settings did not follow target switch");
            major->setValue(21);
            pump125();
            CHECK125(other->activeGraph()->majorTickLength() == 21
                             && page->activeGraph()->majorTickLength() == oldMajor,
                     "editing new target affected old graph");
        }

        window->activateSubWindow(page);
        dock->setTargetMultiLayer(page, true);
        dock->switchToInspectorPage(GraphInspectorDock::PageTabLegend);
        pump125();
        auto *legendSize = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorLegendFontSize"));
        auto *placement = dock->findChild<QToolButton *>(QStringLiteral("InspectorLegendPlacement"));
        auto *placementBody = dock->findChild<QWidget *>(QStringLiteral("InspectorLegendPlacementBody"));
        CHECK125(legendSize && placement && placementBody, "legend controls missing");
        if (legendSize && placement && placementBody) {
            CHECK125(placementBody->isHidden() && legendSize->isVisibleTo(dock),
                     "legend size must be accessible while placement is folded");
            placement->click();
            CHECK125(!placementBody->isHidden(), "legend placement cannot be expanded");
        }

        ModernRibbonBar *ribbon = window->modernRibbonBar();
        CHECK125(ribbon != nullptr, "ribbon missing");
        if (ribbon) {
            Table *source = window->newTable(QStringLiteral("Source125"), 4, 2);
            source->setColName(1, QStringLiteral("B_C"));
            for (int row = 0; row < 4; ++row) {
                source->setCell(row, 0, row);
                source->setCell(row, 1, row + 1);
            }
            MultiLayer *sourcePlot = window->multilayerPlot(
                    source, {QStringLiteral("Source125_B_C")}, Graph::Line);
            Table *collision = window->newTable(QStringLiteral("Source125_B"), 4, 2);
            collision->setColName(1, QStringLiteral("C"));
            CHECK125(sourcePlot && sourcePlot->activeGraph(), "source navigation setup failed");
            if (sourcePlot && sourcePlot->activeGraph()) {
                window->activateSubWindow(sourcePlot);
                window->showCurveWorksheet(sourcePlot->activeGraph(), 0);
                pump125();
                CHECK125(window->d_workspace.activeSubWindow() == source,
                         "curve navigation opened a similarly named unrelated table");
                CHECK125(source->firstSelectedColumn() == 1,
                         "curve navigation did not select its data column");
            }
            Table *roleTable = window->newTable(QStringLiteral("Role125"), 3, 2);
            window->activateSubWindow(roleTable);
            roleTable->show();
            ribbon->setCurrentTabIndex(4);
            pump125();
            roleTable->deselect();
            CHECK125(roleTable->selectedColumns().isEmpty(),
                     "role test could not start with no selected column");
            auto *setLabel = ribbon->findChild<QToolButton *>("RibbonWorksheetSetLabelBtn");
            CHECK125(setLabel && setLabel->isEnabled(), "worksheet label role entry missing");
            if (setLabel) {
                const auto mode = roleTable->column(0)->columnMode();
                const auto designation = roleTable->column(0)->plotDesignation();
                setLabel->click();
                CHECK125(roleTable->column(0)->columnMode() == mode
                                 && roleTable->column(0)->plotDesignation() == designation,
                         "unselected column was silently changed");
                roleTable->selectAllTable();
                setLabel->click();
                CHECK125(roleTable->column(0)->columnMode() == SciDAVis::ColumnMode::Text,
                         "explicitly selected columns cannot be set as labels");
            }
            window->activateSubWindow(page);
            pump125();
            const char *names[] = { "RibbonHomeGraphFormatBtn", "RibbonFormatCurveBtn",
                                    "RibbonFormatAxesBtn", "RibbonFormatTextBtn" };
            const GraphInspectorDock::InspectorPageIndex pages[] = {
                GraphInspectorDock::PageTabCurve, GraphInspectorDock::PageTabCurve,
                GraphInspectorDock::PageTabAxis, GraphInspectorDock::PageTabLegend
            };
            for (int i = 0; i < 4; ++i) {
                ribbon->setCurrentTabIndex(i == 0 ? 0 : 5);
                dock->setCollapsedRail(true);
                auto *button = ribbon->findChild<QToolButton *>(QString::fromLatin1(names[i]));
                CHECK125(button && button->isEnabled(), "direct formatting button missing/disabled");
                if (button) {
                    button->click();
                    pump125();
                    CHECK125(!dock->isCollapsedRail() && dock->currentInspectorPage() == pages[i],
                             "format button failed to open intended inspector section");
                }
            }

            Graph3D *export3D = window->newPlot3D();
            auto *saveGraph = ribbon->findChild<QToolButton *>("RibbonSaveGraphBtn");
            CHECK125(export3D && saveGraph, "3D graph export setup missing");
            if (export3D && saveGraph) {
                window->activateSubWindow(export3D);
                export3D->show();
                ribbon->setCurrentTabIndex(5);
                pump125();
                bool openedImageDialog = false;
                qApp->setProperty("torigraph_noninteractive", QVariant());
                QTimer::singleShot(0, qApp, [&]() {
                    if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                        openedImageDialog = qobject_cast<ImageExportDialog *>(dialog) != nullptr;
                        dialog->reject();
                    }
                });
                saveGraph->click();
                pump125();
                CHECK125(openedImageDialog, "3D ribbon export did not open the save dialog");
                qApp->setProperty("torigraph_noninteractive", true);
            }
            window->activateSubWindow(page);
            pump125();
        }

        qApp->setProperty("torigraph_noninteractive", QVariant());
        GraphMiniToolbar::setMiniToolbarEnabled(true);
        GraphMiniToolbar *bar = GraphMiniToolbar::instance();
        Graph *graph = page->activeGraph();
        bar->popupForAxis(graph, QwtPlot::xBottom, QPoint(180, 180));
        captureMini125(bar, QStringLiteral("mini-axis"));
        const double oldAxisSize = graph->axisFont(QwtPlot::xBottom).pointSizeF();
        const double oldAxisTitleSize = graph->axisTitleFont(QwtPlot::xBottom).pointSizeF();
        // The tick numbers readout sets the tick numbers only; the axis title has its own
        // readout (2026-12-07, Suite 127).
        CHECK125(inputSize125(bar, "onAxisPickFontSize", 23.5), "direct axis size dialog missing");
        CHECK125(std::fabs(graph->axisFont(QwtPlot::xBottom).pointSizeF() - 23.5) < 0.01
                         && std::fabs(graph->axisTitleFont(QwtPlot::xBottom).pointSizeF()
                                      - oldAxisTitleSize)
                                 < 0.01,
                 "direct axis size lost fractional value");
        const int undoIndex = page->undoStack()->index();
        CHECK125(inputSize125(bar, "onAxisPickFontSize", 30.0, false), "cancel size dialog missing");
        CHECK125(page->undoStack()->index() == undoIndex
                         && std::fabs(graph->axisFont(QwtPlot::xBottom).pointSizeF() - 23.5) < 0.01,
                 "cancel changed size or undo history");
        {
            // OK without editing: a scaled tick size (13.2857 pt, shown as 13.3) and a
            // different title size must both stay, with no new Undo entry.
            QFont tick = graph->axisFont(QwtPlot::xBottom);
            tick.setPointSizeF(13.2857);
            graph->setAxisFont(QwtPlot::xBottom, tick);
            QFont axTitle = graph->axisTitleFont(QwtPlot::xBottom);
            axTitle.setPointSizeF(17.0);
            graph->setAxisTitleFont(QwtPlot::xBottom, axTitle);
            const int idx = page->undoStack()->index();
            CHECK125(inputSize125(bar, "onAxisPickFontSize", 13.3), "unchanged size dialog missing");
            CHECK125(page->undoStack()->index() == idx
                             && std::fabs(graph->axisFont(QwtPlot::xBottom).pointSizeF() - 13.2857)
                                     < 0.001
                             && std::fabs(graph->axisTitleFont(QwtPlot::xBottom).pointSizeF() - 17.0)
                                     < 0.01,
                     "OK without editing changed the size or added an Undo entry");
            tick.setPointSizeF(23.5);
            graph->setAxisFont(QwtPlot::xBottom, tick);
            axTitle.setPointSizeF(23.5);
            graph->setAxisTitleFont(QwtPlot::xBottom, axTitle);
        }
        bar->cancelScheduledAndHide();
        page->undoStack()->undo();
        pump125();
        graph = page->activeGraph();
        CHECK125(std::fabs(graph->axisFont(QwtPlot::xBottom).pointSizeF() - oldAxisSize) < 0.01,
                 "direct axis size Undo failed");
        bar->popupForAxis(graph, QwtPlot::xBottom, QPoint(180, 180));
        QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
        QToolButton *more = nullptr;
        for (auto *candidate : bar->findChildren<QToolButton *>(QStringLiteral("MiniMoreActions"))) {
            if (!candidate->isHidden())
                more = candidate;
        }
        CHECK125(more != nullptr, "axis setup menu missing");
        if (more) {
            const bool beforeReverse = graph->plotWidget()->axisScaleEngine(QwtPlot::xBottom)
                                               ->testAttribute(QwtScaleEngine::Inverted);
            bool sawMenu = false;
            QTimer::singleShot(0, qApp, [&]() {
                if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                    sawMenu = true;
                    CHECK125(menu->actions().size() >= 7, "secondary axis commands were lost");
                    menu->setActiveAction(menu->actions().first());
                    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                    QApplication::sendEvent(menu, &enter);
                }
            });
            more->click();
            CHECK125(sawMenu && graph->plotWidget()->axisScaleEngine(QwtPlot::xBottom)
                                                ->testAttribute(QwtScaleEngine::Inverted) != beforeReverse,
                     "axis setup command did not execute through the menu");
            bar->cancelScheduledAndHide();
            page->undoStack()->undo();
            pump125();
            graph = page->activeGraph();
            CHECK125(graph->plotWidget()->axisScaleEngine(QwtPlot::xBottom)
                                             ->testAttribute(QwtScaleEngine::Inverted) == beforeReverse,
                     "axis setup menu Undo failed");
            bar->popupForAxis(graph, QwtPlot::xBottom, QPoint(180, 180));
            QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
            more = nullptr;
            for (auto *candidate : bar->findChildren<QToolButton *>(QStringLiteral("MiniMoreActions"))) {
                if (!candidate->isHidden())
                    more = candidate;
            }
            const int originalUndo = page->undoStack()->index();
            const int otherUndo = other->undoStack()->index();
            if (more) {
                QTimer::singleShot(0, qApp, [&]() {
                    if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                        bar->popupForAxis(other->activeGraph(), QwtPlot::xBottom, QPoint(180, 180));
                        menu->setActiveAction(menu->actions().first());
                        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                        QApplication::sendEvent(menu, &enter);
                    }
                });
                more->click();
                CHECK125(page->undoStack()->index() == originalUndo
                                 && other->undoStack()->index() == otherUndo,
                         "stale setup menu applied a command after target switch");
                bar->cancelScheduledAndHide();
            }
        }
        if (!graph->legend())
            graph->newLegend();
        bar->popupForLegend(graph, graph->legend(), QPoint(180, 180));
        captureMini125(bar, QStringLiteral("mini-legend"));
        CHECK125(inputSize125(bar, "onLegendPickFontSize", 18.5), "direct legend size dialog missing");
        CHECK125(std::fabs(graph->legend()->font().pointSizeF() - 18.5) < 0.01,
                 "direct legend size did not apply");
        bar->popupForCurve(graph, 0, QPoint(180, 180));
        captureMini125(bar, QStringLiteral("mini-curve"));
        bool foundMenu = false;
        QTimer::singleShot(0, qApp, [&]() {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *menu = qobject_cast<QMenu *>(widget);
                if (!menu || !menu->isVisible())
                    continue;
                for (QAction *action : menu->actions()) {
                    if (action->data().toInt() != int(Qt::DashLine))
                        continue;
                    foundMenu = true;
                    menu->setActiveAction(action);
                    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                    QApplication::sendEvent(menu, &enter);
                    return;
                }
                menu->close();
            }
        });
        CHECK125(QMetaObject::invokeMethod(bar, "onCurvePickLineStyle", Qt::DirectConnection),
                 "line style picker slot missing");
        pump125();
        CHECK125(foundMenu && graph->curve(0)->pen().style() == Qt::DashLine,
                 "line style picker did not apply dashed line");
        bar->cancelScheduledAndHide();
    }

    GraphMiniToolbar::setMiniToolbarEnabled(previousMini);
    qApp->setProperty("torigraph_noninteractive", true);
    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);
    if (failures125 == 0)
        std::cout << "[PASS] Suite 125 everyday formatting passed\n";
    return failures125 == 0 ? 0 : 1;
}
