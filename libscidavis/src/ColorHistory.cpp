/***************************************************************************
    File                 : ColorHistory.cpp
    Project              : ToriGraph
    Description          : Recently used colours and the shared colour chooser
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 ***************************************************************************/
#include "ColorHistory.h"
#include "ApplicationWindow.h"
#include "SafeModalDialog.h"

#include <QColorDialog>
#include <QCursor>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QStringList>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace {
const char *const kSettingsKey = "/General/RecentColors";

struct NamedColor
{
    QRgb rgb;
    const char *name;
};

// Origin's default colour list, in Origin's order (the first 24 entries of ColorButton::colors[]
// follow the same list).
const NamedColor kOriginColors[] = {
    { 0xFF000000, QT_TRANSLATE_NOOP("ColorPickerPopup", "Black") },
    { 0xFFFF0000, QT_TRANSLATE_NOOP("ColorPickerPopup", "Red") },
    { 0xFF00FF00, QT_TRANSLATE_NOOP("ColorPickerPopup", "Green") },
    { 0xFF0000FF, QT_TRANSLATE_NOOP("ColorPickerPopup", "Blue") },
    { 0xFF00FFFF, QT_TRANSLATE_NOOP("ColorPickerPopup", "Cyan") },
    { 0xFFFF00FF, QT_TRANSLATE_NOOP("ColorPickerPopup", "Magenta") },
    { 0xFFFFFF00, QT_TRANSLATE_NOOP("ColorPickerPopup", "Yellow") },
    { 0xFF808000, QT_TRANSLATE_NOOP("ColorPickerPopup", "Dark Yellow") },
    { 0xFF000080, QT_TRANSLATE_NOOP("ColorPickerPopup", "Navy") },
    { 0xFF800080, QT_TRANSLATE_NOOP("ColorPickerPopup", "Purple") },
    { 0xFF800000, QT_TRANSLATE_NOOP("ColorPickerPopup", "Wine") },
    { 0xFF008000, QT_TRANSLATE_NOOP("ColorPickerPopup", "Olive") },
    { 0xFF008080, QT_TRANSLATE_NOOP("ColorPickerPopup", "Dark Cyan") },
    { 0xFF0000A0, QT_TRANSLATE_NOOP("ColorPickerPopup", "Royal") },
    { 0xFFFF8000, QT_TRANSLATE_NOOP("ColorPickerPopup", "Orange") },
    { 0xFF8000FF, QT_TRANSLATE_NOOP("ColorPickerPopup", "Violet") },
    { 0xFFFF0080, QT_TRANSLATE_NOOP("ColorPickerPopup", "Pink") },
    { 0xFFFFFFFF, QT_TRANSLATE_NOOP("ColorPickerPopup", "White") },
    { 0xFFC0C0C0, QT_TRANSLATE_NOOP("ColorPickerPopup", "LT Gray") },
    { 0xFFA0A0A4, QT_TRANSLATE_NOOP("ColorPickerPopup", "Gray") },
    { 0xFFFFFF80, QT_TRANSLATE_NOOP("ColorPickerPopup", "LT Yellow") },
    { 0xFF80FFFF, QT_TRANSLATE_NOOP("ColorPickerPopup", "LT Cyan") },
    { 0xFFFF80FF, QT_TRANSLATE_NOOP("ColorPickerPopup", "LT Magenta") },
    { 0xFF808080, QT_TRANSLATE_NOOP("ColorPickerPopup", "Dark Gray") },
};

QString colorKey(const QColor &c)
{
    return c.name(QColor::HexArgb).toUpper();
}

QStringList storedColors()
{
    return ApplicationWindow::getSettings().value(QLatin1String(kSettingsKey)).toStringList();
}
} // namespace

namespace ColorHistory {

void add(const QColor &c)
{
    if (!c.isValid())
        return;
    const QString key = colorKey(c);
    QStringList list = storedColors();
    list.removeAll(key);
    list.prepend(key);
    while (list.size() > kMaxColors)
        list.removeLast();
    QSettings &s = ApplicationWindow::getSettings();
    s.setValue(QLatin1String(kSettingsKey), list);
    s.sync();
}

QList<QColor> recent(int max)
{
    QList<QColor> out;
    for (const QString &k : storedColors()) {
        if (out.size() >= max)
            break;
        const QColor c(k);
        if (c.isValid())
            out << c;
    }
    return out;
}

void clear()
{
    QSettings &s = ApplicationWindow::getSettings();
    s.remove(QLatin1String(kSettingsKey));
    s.sync();
}

QList<QColor> originDefaultColors()
{
    QList<QColor> out;
    for (const NamedColor &nc : kOriginColors)
        out << QColor::fromRgba(nc.rgb);
    return out;
}

} // namespace ColorHistory

QColor ColorPickerPopup::pick(QWidget *anchor, const QColor &initial, const QString &title,
                              bool allowAlpha)
{
    if (ApplicationWindow::isNonInteractiveContext(anchor))
        return QColor();

    QPointer<QWidget> anchorGuard(anchor);
    const QString dlgTitle = title.isEmpty() ? tr("Select Color") : title;

    QMenu popup;
    popup.setObjectName(QStringLiteral("ColorPickerPopup"));
    QWidget *panel = new QWidget(&popup);
    QVBoxLayout *vlay = new QVBoxLayout(panel);
    vlay->setContentsMargins(8, 8, 8, 8);
    vlay->setSpacing(6);

    QColor chosen;
    bool openMore = false;

    auto addRow = [&](const QString &heading, const QList<QColor> &colors,
                      const QStringList &names, const QString &objectName) {
        QLabel *lbl = new QLabel(heading, panel);
        lbl->setStyleSheet(QStringLiteral(
                "QLabel { font-size: 9pt; font-weight: 600; color: #475569; }"));
        vlay->addWidget(lbl);
        QGridLayout *grid = new QGridLayout();
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(4);
        grid->setVerticalSpacing(4);
        constexpr int cols = 8;
        for (int i = 0; i < colors.size(); ++i) {
            const QColor col = colors.at(i);
            QToolButton *sw = new QToolButton(panel);
            sw->setObjectName(objectName);
            sw->setProperty("swatchColor", col);
            sw->setFixedSize(22, 22);
            sw->setCursor(Qt::PointingHandCursor);
            const QString hex = col.name(QColor::HexRgb).toUpper();
            sw->setToolTip(i < names.size() && !names.at(i).isEmpty()
                                   ? QStringLiteral("%1 (%2)").arg(names.at(i), hex)
                                   : hex);
            const bool isCurrent = initial.isValid() && initial.rgb() == col.rgb();
            sw->setStyleSheet(QStringLiteral("QToolButton { background-color: %1; border: %2; "
                                             "border-radius: 3px; }"
                                             "QToolButton:hover { border: 2px solid #2563EB; }")
                                      .arg(hex,
                                           isCurrent ? QStringLiteral("2px solid #2563EB")
                                                     : QStringLiteral("1px solid #94A3B8")));
            QObject::connect(sw, &QToolButton::clicked, &popup, [&popup, &chosen, col]() {
                chosen = col;
                popup.close();
            });
            grid->addWidget(sw, i / cols, i % cols);
        }
        vlay->addLayout(grid);
    };

    QStringList originNames;
    for (const NamedColor &nc : kOriginColors)
        originNames << tr(nc.name);
    addRow(tr("Origin default colors"), ColorHistory::originDefaultColors(), originNames,
           QStringLiteral("ColorPickerOriginSwatch"));

    const QList<QColor> recentColors = ColorHistory::recent();
    if (!recentColors.isEmpty())
        addRow(tr("Recent colors"), recentColors, QStringList(),
               QStringLiteral("ColorPickerRecentSwatch"));

    QPushButton *btnMore = new QPushButton(tr("More Colors..."), panel);
    btnMore->setObjectName(QStringLiteral("ColorPickerMoreColors"));
    QObject::connect(btnMore, &QPushButton::clicked, &popup, [&popup, &openMore]() {
        openMore = true;
        popup.close();
    });
    vlay->addWidget(btnMore);

    QWidgetAction *wa = new QWidgetAction(&popup);
    wa->setDefaultWidget(panel);
    popup.addAction(wa);

    const QPoint pos = anchorGuard ? anchorGuard->mapToGlobal(QPoint(0, anchorGuard->height() + 2))
                                   : QCursor::pos();
    popup.exec(pos);

    if (openMore) {
        QWidget *dlgParent = anchorGuard ? anchorGuard->window() : nullptr;
        QColorDialog::ColorDialogOptions opts = QColorDialog::DontUseNativeDialog;
        if (allowAlpha)
            opts |= QColorDialog::ShowAlphaChannel;
        chosen = SafeModal::getColor(initial.isValid() ? initial : QColor(Qt::black), dlgParent,
                                     dlgTitle, opts);
    }
    if (chosen.isValid())
        ColorHistory::add(chosen);
    return chosen;
}
