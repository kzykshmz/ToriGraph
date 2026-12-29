/***************************************************************************
    File                 : MultiLayer_StylePresets.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Multi layer widget (style presets application, JSON persistence, manager dialog)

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
#include <QVector>
#include <QWidgetList>
#include <QPrinter>
#include <QPrintDialog>
#include <QDateTime>
#include <QApplication>
#include <QScreen>
#include <QMessageBox>
#include "SafeModalDialog.h"
#include <QBitmap>
#include <QImageWriter>
#include <QPainter>
#include <QPicture>
#include <QClipboard>
#include <QMouseEvent>
#include <QAbstractEventDispatcher>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QSaveFile>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QShowEvent>
#include <QSpinBox>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>
#include <QVBoxLayout>
#include <limits>

#if QT_VERSION >= 0x040300
#include <QSvgGenerator>
#endif

#include <qwt_plot.h>
#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_widget.h>
#include <qwt_text_label.h>

#include "MultiLayer.h"
#include "ApplicationWindow.h"
#ifdef Q_OS_WIN
#include "OleServer.h"
#include "EmfPaintDevice.h"
#endif
#include "Plot.h"
#include "Grid.h"
#include "IconLoader.h"
#include "Legend.h"
#include "ArrowMarker.h"
#include "ImageMarker.h"
#include "SelectionMoveResizer.h"
#include "LayerDialog.h"
#include "PlotCurve.h"
#include "FunctionCurve.h"
#include "ColorButton.h"
#include "ScaleDraw.h"
#include "ScalePicker.h"
#include "Spectrogram.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "CanvasInlineTextEditor.h"
#include "GraphStatsAndSurfaceFit.h"
#include "ModernRibbonAndHud.h"
#include "ModernUiTheme.h"
#include "I18nJapanese.h"
#include <cmath>
#include "ExtraPlotTypes.h"
#include "OriginGadgets.h"

#include "QwtErrorPlotCurve.h"
#include "QwtBarCurve.h"
#include "QwtHistogram.h"
#include "BoxCurve.h"
#include "QwtPieCurve.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "globals.h"

#include <qwt_symbol.h>
#include <QFile>
#include <QFrame>
#include <QRegularExpression>
#include <QToolButton>
#include <QMenu>
#include <QDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QUndoStack>
#include <QTimer>
#include <QSignalBlocker>
#include <QPointer>
#include <QSettings>
#include <QStatusBar>
#include <QFileInfo>
#include <QUndoCommand>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QTreeWidget>
#include <QHeaderView>
#include <QScrollBar>
#include <QScrollArea>
#include <QMdiArea>
#include <QSet>
#include <QSignalBlocker>
#include <QPainterPath>
#include <cmath>

#include <gsl/gsl_vector.h>

#include <iostream>
using namespace std;
#include "MultiLayer_Internal.h"
using namespace MultiLayerInternal;

namespace {
bool isPresetManagedValue(double v, const QVector<int> &managed)
{
    for (int m : managed) {
        if (std::fabs(v - double(m)) < 0.05)
            return true;
    }
    return false;
}

bool isPresetManagedValue(double v, const QVector<double> &managed)
{
    for (double m : managed) {
        if (std::fabs(v - m) < 0.05)
            return true;
    }
    return false;
}

//! True if \a content, the text in the parentheses at the end of an axis title, is a unit such as
//! "MPa", "J/(mol K)", "10<sup>-3</sup> s<sup>-1</sup>" or "mass%". Only a unit may be written as
//! "Quantity / Unit": "Yield / theoretical", "PC1 / 50.0%" or "Difference / A - B" read as divisions.
bool isUnitExpression(const QString &content)
{
    if (content.contains(QLatin1String("<sub"), Qt::CaseInsensitive))
        return false;
    static const QRegularExpression kSupOpenRx(QStringLiteral("<sup\\b[^>]*>"),
                                               QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kTagRx(QStringLiteral("<[^>]+>"));
    QString s = content;
    s.replace(kSupOpenRx, QStringLiteral("^"));
    s.remove(kTagRx);
    // One spelling for exponents (⁻¹ -> ^-1), minus signs, micro, ohm and angstrom.
    static const QString kSupChars = QStringLiteral("⁰¹²³⁴⁵⁶⁷⁸⁹⁻⁺");
    QString t;
    bool inSup = false;
    for (const QChar c : qAsConst(s)) {
        const int sup = kSupChars.indexOf(c);
        if (sup >= 0) {
            if (!inSup)
                t += QLatin1Char('^');
            t += QLatin1Char("0123456789-+"[sup]);
        } else {
            t += c;
        }
        inSup = sup >= 0;
    }
    t.replace(QChar(0x2212), QLatin1Char('-'));
    t.replace(QChar(0x00B5), QChar(0x03BC));
    t.replace(QChar(0x2126), QChar(0x03A9));
    t.replace(QChar(0x212B), QChar(0x00C5));
    t = t.simplified();

    // electrode potentials: "V vs. SHE"
    static const QRegularExpression kVersusRx(QStringLiteral("^(\\S+) vs\\.? \\S.*$"));
    const QRegularExpressionMatch versus = kVersusRx.match(t);
    if (versus.hasMatch())
        t = versus.captured(1);
    // "in %", hydrogen, signal to noise
    if (t.startsWith(QLatin1String("in ")) || t == QLatin1String("H") || t == QLatin1String("S/N"))
        return false;

    static const QRegularExpression kWholeRx(QStringLiteral(
            "^(?:(?:mass|weight|wt|at|vol|mol|area)\\.? ?(?:%|ppm|ppb)|% ?(?:RH|IACS|EL)"
            "|(?:質量|重量|原子|体積|面積|モル) ?%"
            "|(?:HV|Hv|HK|HBW|HBS|HB|HRA|HRB|HRC) ?[\\d./]*"
            "|[kM]?(?:N|gf)-m{1,2}|[kM]?W-h|MS/c?m)$"));
    if (kWholeRx.match(t).hasMatch())
        return true;

    // Exponents: "^-1", "^1/2" or "^(1/2)"; without "^" a negative digit, or 2, 3 and 1/2 of a
    // length or time. "A-1" alone is rather the name of a specimen.
    static const QRegularExpression kCaretRx(QStringLiteral(
            "(?<=[^\\s\\d^])\\^(?:\\([+-]?[\\d./]+\\)|[+-]?\\d+(?:\\.\\d+|/\\d+)?)"));
    static const QRegularExpression kNegativeRx(
            QStringLiteral("(?<=[A-Za-z\\x{00C5}\\x{03A9}])-\\d(?![\\dA-Za-z])"));
    static const QRegularExpression kPowerOfLengthRx(
            QStringLiteral("(?<=m|in|ft|s|\\x{00C5})(?:[23]|1/2|½)(?![\\dA-Za-z.])"));
    static const QRegularExpression kSpecimenRx(QStringLiteral("^[A-JL-Z]-\\d$"));
    t.remove(kCaretRx);
    if (!kSpecimenRx.match(t).hasMatch())
        t.remove(kNegativeRx);
    t.remove(kPowerOfLengthRx);

    static const QRegularExpression kSiRx(QStringLiteral(
            "^(?:[kdcmμunpf]?m|[kmμunp]?g|[mμunpf]?s|[kmμunpf]?A|[mμun]?K|[kmμunp]?mol"
            "|[mkMGTP]?Hz|[mμunkM]?N|[kM]?Nm|[mμuhkMGT]?Pa|[mμunpfkMG]?J|[mμunkMGT]?W|[mμunpk]?C"
            "|[mμunkM]?V|[mμunpf]?F|[mμunkMGT]?Ω|[mμukMG]?ohm|[mμunk]?S|[mμunk]?T|[mμun]?H"
            "|[dcmμunk]?[lL]|[mμukMGT]?eV|[mk]?bar|k?cal|[mμun]?rad|m?sr|[kMGT]?Wh|m?Ah|[mμun]M"
            "|[km]?cd|k?l[mx]|[kMGT]?Bq|[mμuk]?(?:Gy|Sv)|k?Oe|[km]G|dBm?|k?gf|tf|[kM]?psi|[kM]si)$"));
    static const QSet<QString> kNames =
            QStringLiteral("% ‰ ppm ppb ppt wppm appm ppmw wtppm min h hr hrs hour hours d day days "
                           "week weeks month months yr year years sec second seconds minute minutes "
                           "deg degree degrees ° °C °F ℃ ℉ Å angstrom in inch inches ft mil lb lbf atm "
                           "torr mTorr mmHg rpm cycle cycles count counts cts cps kcps Mcps CPS px "
                           "pixel pixels voxel voxels pt dyn erg sccm slm Ry hartree μB με "
                           "microstrain MRD mrd HU 秒 分 時間 日 週 月 年 度 個 回 本 点 枚 件 人 円 画素 "
                           "ピクセル ボクセル カウント サイクル")
                    .split(QLatin1Char(' '))
                    .toSet();
    // these name a unit only next to another one: "eV/atom", but "Size (grain)"
    static const QSet<QString> kCounted =
            QStringLiteral("per atom atoms ion ions cell cells grain grains particle particles e "
                           "electron electrons state states point points f.u. sq □ mol-H 原子")
                    .split(QLatin1Char(' '))
                    .toSet();
    static const QRegularExpression kFactorRx(
            QStringLiteral("^[x×]?\\d+(?:\\.\\d+)?(\\^[+-]?\\d+)?$"));
    static const QRegularExpression kTokenRx(QStringLiteral("[^\\s()/*·⋅•・∙√]+"));
    bool hasUnit = false;
    QRegularExpressionMatchIterator it = kTokenRx.globalMatch(t);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        QString name = m.captured();
        if (name == QLatin1String("x") || name == QStringLiteral("×"))
            continue;
        const QRegularExpressionMatch factor = kFactorRx.match(name);
        if (factor.hasMatch()) {
            // "10^3 MPa", "×1000 counts" and "1/s" have a factor, "10 nm" and "day 1" a value.
            const QString before = t.left(m.capturedStart()).trimmed();
            const bool power = !factor.captured(1).isEmpty();
            if (!power && name.at(0).isDigit() && !before.endsWith(QLatin1Char('/'))
                && !before.endsWith(QStringLiteral("×"))
                && !t.mid(m.capturedEnd()).trimmed().startsWith(QLatin1Char('/')))
                return false;
            hasUnit = hasUnit || power;
            continue;
        }
        if (kCounted.contains(name))
            continue;
        if (name.endsWith(QLatin1Char('.')))
            name.chop(1);
        // long names with any capitals; "In" and "Pt" are elements
        if (!kSiRx.match(name).hasMatch() && !kNames.contains(name)
            && !(name.size() > 3 && kNames.contains(name.toLower())))
            return false;
        hasUnit = true;
    }
    return hasUnit;
}

//! Whether a preset may turn the names below the x axis. 0 degrees set by the user stay; those
//! read from an older project may be the angle nobody has chosen.
bool mayTiltLabels(Graph *g)
{
    return g->labelsRotation(QwtPlot::xBottom) == 0
            && g->labelAngle(QwtPlot::xBottom) != Graph::LabelAngle::User;
}

} // namespace

QString Graph::slashUnitInTitle(const QString &title)
{
    const QString tr = title.trimmed();
    if (!tr.endsWith(QLatin1Char(')')) || tr.contains(QLatin1String(" / ")))
        return title;
    int depth = 0;
    int openIdx = -1;
    for (int idx = tr.size() - 1; idx >= 0; --idx) {
        const QChar c = tr.at(idx);
        if (c == QLatin1Char(')')) {
            ++depth;
        } else if (c == QLatin1Char('(')) {
            --depth;
            if (depth == 0) {
                openIdx = idx;
                break;
            }
        }
    }
    if (openIdx < 2 || !tr.at(openIdx - 1).isSpace())
        return title;
    const QString base = tr.left(openIdx).trimmed();
    const QString unit = tr.mid(openIdx + 1, tr.size() - openIdx - 2).trimmed();
    static const QRegularExpression kTemperCodeRx(QStringLiteral("^(?:T\\d+|O|F|H\\d+|RRA)$"));
    const bool keepParen =
            base.isEmpty() || !isUnitExpression(unit) || kTemperCodeRx.match(unit).hasMatch();
    return keepParen ? title : base + QStringLiteral(" / ") + unit;
}

void MultiLayer::applyStylePreset(StylePreset preset)
{
    QString id = QStringLiteral("isij_85mm");
    if (preset == StylePresentationSlide28pt)
        id = QStringLiteral("slide_28pt");

    GraphStylePresetSpec spec;
    if (!findStylePreset(id, &spec)) {
        const QVector<GraphStylePresetSpec> defs = defaultBuiltInStylePresets();
        const int idx = qBound(0, static_cast<int>(preset), defs.size() - 1);
        spec = defs.at(idx);
    }
    applyStylePresetSpec(spec);
}

bool MultiLayer::applyStylePresetById(const QString &idOrName)
{
    GraphStylePresetSpec spec;
    if (!findStylePreset(idOrName, &spec))
        return false;
    applyStylePresetSpec(spec);
    return true;
}

void MultiLayer::applyStylePresetSpec(const GraphStylePresetSpec &spec)
{
    const bool suppressUndo = property("torigraph_suppress_preset_undo").toBool();
    const QString beforeSnap = suppressUndo ? QString() : captureUndoSnapshot();
    QScopedValueRollback<bool> keepLabelAngles(d_keep_label_angles, true);
    clearCtrlFontGestureBaseline();
    d_user_zoomed = false;
    d_applied_style_preset_id = spec.id;
    // Remembered for graph.to_python and .sciprj persistence.
    setProperty("toriAppliedStylePreset", spec.id);

    const bool isIsijFormat = spec.formatIsijUnitSlash;
    const bool isSlidePreset = spec.largeSlideLayout;
    const QString fontFam = spec.fontFamily.trimmed().isEmpty() ? QStringLiteral("Arial")
                                                                : spec.fontFamily.trimmed();

    d_keep_aspect_ratio = spec.keepAspectRatio;
    d_target_aspect_ratio = (spec.pageHeightMm > 1e-6)
            ? (spec.pageWidthMm / spec.pageHeightMm)
            : 1.0;
    setPageBackgroundColor(spec.pageBackground.isValid() ? spec.pageBackground : QColor(Qt::white));

    double pageW = qBound(20.0, spec.pageWidthMm, 1000.0);
    double pageH = qBound(20.0, spec.pageHeightMm, 1000.0);
    const int targetDpi = qBound(72, spec.targetDpi, 2400);
    const int marginPx = qBound(0, spec.marginPx, 80);
    const Graph::FramePreset framePreset = static_cast<Graph::FramePreset>(
            qBound(0, spec.framePreset, 3));
    const int axisLw = qBound(1, spec.axisLineWidth, 10);
    const int minTickLen = qBound(0, spec.minorTickLen, 20);
    const int majTickLen = qBound(0, spec.majorTickLen, 30);

    QFont titleFnt(fontFam, qMax(5, qRound(spec.axisTitlePt)),
                   spec.boldTitle ? QFont::Bold : QFont::Normal, false);
    titleFnt.setPointSizeF(qBound(5.0, spec.axisTitlePt, 72.0));
    titleFnt.setBold(spec.boldTitle);

    QFont tickFnt(fontFam, qMax(5, qRound(spec.tickLabelPt)),
                  spec.boldTick ? QFont::Bold : QFont::Normal, false);
    tickFnt.setPointSizeF(qBound(5.0, spec.tickLabelPt, 72.0));
    tickFnt.setBold(spec.boldTick);

    QFont legFnt(fontFam, qMax(5, qRound(spec.legendPt)),
                 spec.boldLegend ? QFont::Bold : QFont::Normal, false);
    legFnt.setPointSizeF(qBound(5.0, spec.legendPt, 72.0));
    legFnt.setBold(spec.boldLegend);

    const int legFrame = qBound(0, spec.legendFrame, 2);
    const QColor legBg(255, 255, 255, (legFrame == Legend::None) ? 0 : 235);
    const double targetCurveWidth = (spec.curveWidthF > 0.0)
            ? qBound(0.5, spec.curveWidthF, 20.0)
            : double(qBound(1, spec.minCurveWidth, 20));
    const int minSymSize = qBound(0, spec.minSymbolSize, 100);
    // Values regarded as "not customised by the user": the application defaults used for new
    // curves plus every known preset's value.
    QVector<double> managedCurveWidths;
    QVector<int> managedSymbolSizes;
    {
        ApplicationWindow *mApp = findMultiLayerApp(this);
        managedCurveWidths << double(mApp ? mApp->defaultCurveLineWidth : 2) << 2.0;
        managedSymbolSizes << (mApp ? mApp->defaultSymbolSize : 9) << 9;
        for (const GraphStylePresetSpec &ps : listStylePresets()) {
            const double pw = (ps.curveWidthF > 0.0) ? ps.curveWidthF : double(ps.minCurveWidth);
            if (!isPresetManagedValue(pw, managedCurveWidths))
                managedCurveWidths << pw;
            if (!managedSymbolSizes.contains(ps.minSymbolSize))
                managedSymbolSizes << ps.minSymbolSize;
        }
    }
    const QString undoLabel = spec.name.trimmed().isEmpty()
            ? tr("Apply Style Preset")
            : tr("Apply Preset: %1").arg(spec.name.trimmed());

    titleFnt.setHintingPreference(QFont::PreferNoHinting);
    tickFnt.setHintingPreference(QFont::PreferNoHinting);
    legFnt.setHintingPreference(QFont::PreferNoHinting);

    // E7: multi-panel figures get either "preset size per panel" or an explicit journal
    // double-column width (175 mm). The old 0.85/0.90 shrink factors produced odd sizes such as
    // 153 x 85 mm.
    d_last_preset_warnings.clear();
    // 改善候補 13・24: プリセットが目盛りの数・数字の傾き、太字、文字色を変えたら知らせる。
    // 適用前の状態を控えておき、最後に比べる。
    struct PresetTickBefore
    {
        QPointer<Graph> graph;
        int maxMajor[QwtPlot::axisCnt];
        int rotation[QwtPlot::axisCnt];
    };
    QVector<PresetTickBefore> presetTicksBefore;
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = qobject_cast<Graph *>(graphsList.at(i));
        if (!gr || !gr->plotWidget())
            continue;
        PresetTickBefore tb;
        tb.graph = gr;
        for (int a = 0; a < QwtPlot::axisCnt; ++a) {
            tb.maxMajor[a] = gr->plotWidget()->axisMaxMajor(a);
            tb.rotation[a] = gr->labelsRotation(a);
        }
        presetTicksBefore.append(tb);
    }
    QStringList presetBoldDropped;
    bool presetTextColorReset = false;
    const int panelCols = qMax(1, cols);
    const int panelRows = qMax(1, rows);
    if (panelCols > 1 || panelRows > 1) {
        if (spec.id.compare(QLatin1String("journal_2col_175mm"), Qt::CaseInsensitive) == 0
            || pageW >= 150.0) {
            if (pageH < 150.0 && panelRows > 1)
                pageH = qBound(20.0, pageH * double(panelRows), 1000.0);
        } else if (multiPanelSizing() == PanelSizingTwoColumn175) {
            const double aspectHW = (pageW > 1e-6) ? (pageH / pageW) : 1.0;
            const double panelW = 175.0 / double(panelCols);
            pageW = 175.0;
            pageH = qBound(20.0, panelW * aspectHW * double(panelRows), 1000.0);
        } else {
            pageW = qBound(20.0, pageW * double(panelCols), 1000.0);
            pageH = qBound(20.0, pageH * double(panelRows), 1000.0);
        }
    }
    // The legend that the program placed on a graph of several bars, inside the frame or outside
    // because it was too large for it, is placed anew with the fonts and the page of the preset.
    QHash<Graph *, bool> barLegends; // true: always outside (100 % bars)
    for (int k = 0; k < graphsList.count(); ++k) {
        Graph *gk = qobject_cast<Graph *>(graphsList.at(k));
        if (!gk || !gk->plotWidget() || !gk->isLegendVisible() || gk->curves() < 2)
            continue;
        const QVariant anchor = gk->plotWidget()->property("_toriLegendAnchor");
        const int mark = gk->plotWidget()->property("_toriBarLegendOutside").toInt();
        const bool outside = mark > 0 && anchor.toInt() == int(Graph::LegendOutsideRight);
        bool bars = outside || (anchor.isValid() && anchor.toInt() == Graph::LegendAutoAvoidData);
        for (int c = 0; c < gk->curves() && bars; ++c)
            bars = gk->curveType(c) == Graph::VerticalBars
                    || gk->curveType(c) == Graph::HorizontalBars;
        if (!bars)
            continue;
        if (outside) {
            gk->plotWidget()->setProperty("_outsideRightMargin", 0);
            gk->plotWidget()->setProperty("_toriLegendAnchor", QVariant());
        }
        barLegends.insert(gk, outside && mark == 2);
    }
    if (panelCols <= 1 && panelRows <= 1 && pageW < 110.0) {
        for (int k = 0; k < graphsList.count(); ++k) {
            const Graph *gk = qobject_cast<const Graph *>(graphsList.at(k));
            if (gk && !d_inset_specs.contains(const_cast<Graph *>(gk)) && !gk->linkedParentLayer()
                && gk->isLegendVisible() && gk->plotWidget()
                && gk->plotWidget()->property("_outsideRightMargin").toInt() > 0) {
                // 監査 20: a preset named for its width says when the page is wider than that.
                d_last_preset_warnings
                        << tr("The legend is outside the frame, so the page width was set to "
                              "%1 mm instead of %2 mm.")
                                   .arg(115)
                                   .arg(pageW, 0, 'g', 4);
                pageW = 115.0;
                break;
            }
        }
    }

    setMargins(marginPx, marginPx, marginPx, marginPx);
    const double desiredUpperZoom = (pageW <= 110.0 && pageH <= 110.0) ? 1.6 : 1.0;
    {
        const bool prevInternalZoom = d_internal_zoom_change;
        d_internal_zoom_change = true;
        setPageZoom(1.0);
        d_internal_zoom_change = prevInternalZoom;
    }
    d_zoom_applied_lcanvas = QSize();
    d_zoom_base_lcanvas = QSizeF();
    for (int i = 0; i < graphsList.count(); ++i) {
        if (Graph *gr = qobject_cast<Graph *>(graphsList.at(i))) {
            gr->setProperty(kZoomAppliedGeomProp, QVariant());
            gr->setProperty(kZoomBaseGeomProp, QVariant());
            gr->setProperty(kZoomBaseFrameProp, QVariant());
            gr->setProperty(kZoomAppliedFrameProp, QVariant());
        }
    }
    // グラフ操作改善 2: 明示的に当てたプリセットは、ページとともに描画枠の大きさも決め直す。
    // 前に固定した枠（作成時の正方形プリセットなど）を残すと、175 mm 2段組のような横長の
    // プリセットでも正方形のまま描かれる。正方形のプリセットは後段の 70 % 処理で枠を固定し直す。
    d_frame_mm = QSizeF();
    d_frame_clamped = false;
    setPageSizePhysical(pageW, pageH, UnitMm, targetDpi);
    const double panelW = pageW / double(qMax(1, panelCols));
    const double panelH = pageH / double(qMax(1, panelRows));
    const double specAspect =
            (spec.pageHeightMm > 1e-6) ? (spec.pageWidthMm / spec.pageHeightMm) : 1.0;
    const double cellAspect = (panelH > 1.0) ? (panelW / panelH) : 1.0;
    d_keep_aspect_ratio = spec.keepAspectRatio;
    const bool isSquarePagePreset = d_keep_aspect_ratio
            && ((panelH > 1.0 && qAbs(cellAspect - 1.0) <= 0.12)
                || (panelCols == 1 && panelRows == 1 && qAbs(specAspect - 1.0) <= 0.12));
    d_target_aspect_ratio = isSquarePagePreset ? 1.0 : cellAspect;
    for (int i = 0; i < graphsList.count(); ++i) {
        // A circle or a composition triangle must keep equal scales in x and y on any page.
        const Graph *gr = qobject_cast<const Graph *>(graphsList.at(i));
        if (gr && !d_inset_specs.contains(const_cast<Graph *>(gr))
            && (gr->isPolarPlot() || gr->isTernaryPlot() || gr->isPoleFigurePlot())) {
            d_keep_aspect_ratio = true;
            d_target_aspect_ratio = 1.0;
        }
    }

    static const QRegularExpression kBoldTagRx(QStringLiteral("</?b\\s*>"),
                                               QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kPanelLabelMarkerRx(
            QStringLiteral("^\\s*\\(?[A-Za-z0-9]{1,2}\\)?\\.?\\s*$"));
    auto isFitCalloutText = [](const QString &trimmedMrkText) -> bool {
        return trimmedMrkText.contains(QStringLiteral("R\u00B2"))
                || trimmedMrkText.contains(QLatin1String("R^2"))
                || trimmedMrkText.contains(QLatin1String("Chi^2"))
                || trimmedMrkText.contains(QLatin1String("ln <i>L</i>"))
                || trimmedMrkText.contains(QLatin1String("ln L"))
                || (trimmedMrkText.contains(QLatin1Char('='))
                    && trimmedMrkText.contains(QStringLiteral("\u00B1")));
    };

    QVector<bool> legendWasDefaultTopLeft(graphsList.count(), false);

    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (!gr || !gr->plotWidget())
            continue;

        const bool isInset = d_inset_specs.contains(gr);
        const bool isLinkedOverlay = (gr->linkedParentLayer() != nullptr);

        if (!isLinkedOverlay && !isInset) {
            if (Legend *leg = gr->legend()) {
                const QRect cRect = gr->plotWidget()->plotLayout()->canvasRect();
                const QRect lRect = leg->rect();
                if (cRect.width() > 30 && cRect.height() > 30) {
                    if (lRect.left() <= cRect.width() * 0.28
                        && lRect.top() <= cRect.height() * 0.28) {
                        legendWasDefaultTopLeft[i] = true;
                    }
                } else {
                    legendWasDefaultTopLeft[i] = true;
                }
            }
            if (gr->isPoleFigurePlot()) {
                if (!gr->hasColorScaleOnAxis(QwtPlot::yRight))
                    gr->enableAxis(QwtPlot::yRight, false);
                gr->drawCanvasFrame(false, 0);
                gr->drawAxesBackbones(false);
            } else if (!gr->isTernaryPlot() && !gr->isPolarPlot() && !gr->isPiePlot()) {
                gr->drawCanvasFrame(false, 0);
                // The frame preset switches the left and bottom tick labels and a colour bar on.
                // Keep what was hidden on purpose, e.g. the inner labels of shared axes.
                const QStringList labelsBefore = gr->enabledTickLabels();
                const QVector<bool> axesBefore = gr->enabledAxes();
                gr->applyFramePreset(framePreset);
                for (int a : { int(QwtPlot::yLeft), int(QwtPlot::xBottom) }) {
                    if (labelsBefore.value(a) == QLatin1String("0"))
                        gr->setTickLabelsOnAxis(a, false);
                }
                gr->hideColorBarAxes(axesBefore);
                for (int k = 0; k < graphsList.count(); ++k) {
                    Graph *ch = qobject_cast<Graph *>(graphsList.at(k));
                    if (!ch || ch->linkedParentLayer() != gr)
                        continue;
                    if (Plot *pPlot = gr->plotWidget()) {
                        if (ch->xLinkMode() != 0) {
                            pPlot->setMajorTicksType(QwtPlot::xTop, ScaleDraw::None);
                            pPlot->setMinorTicksType(QwtPlot::xTop, ScaleDraw::None);
                        }
                        if (ch->yLinkMode() != 0) {
                            pPlot->setMajorTicksType(QwtPlot::yRight, ScaleDraw::None);
                            pPlot->setMinorTicksType(QwtPlot::yRight, ScaleDraw::None);
                        }
                    }
                }
            } else {
                for (int a = 0; a < QwtPlot::axisCnt; ++a)
                    gr->enableAxis(a, false);
                gr->drawAxesBackbones(false);
            }
            // Presets use the same unfilled layer as a new graph (white at 0 % opacity), so the
            // page colour shows through and a slide or figure gets no extra white box.
            gr->setBackgroundColor(QColor(255, 255, 255, 0));
            gr->setCanvasBackground(QColor(255, 255, 255, 0));
        } else if (isInset) {
            gr->setBackgroundColor(QColor(255, 255, 255, 0));
            gr->setCanvasBackground(QColor(Qt::white));
            gr->setAutoFillBackground(false);
            if (gr->plotWidget()) {
                gr->plotWidget()->setAutoFillBackground(false);
                gr->plotWidget()->setMargin(4);
            }
        }

        gr->setTicksLinewidth(0); // プリセットでは目盛線を枠線と同じ太さにする
        if (isInset) {
            gr->setAxesLinewidth(1);
            gr->setTicksLength(2, 4);
        } else {
            gr->setAxesLinewidth(axisLw);
            gr->changeTicksLength(minTickLen, majTickLen);
        }

        Plot *plot = gr->plotWidget();
        if (plot->property("_toriLinkedTopTitleSpacing").isValid()) {
            if (plot->plotLayout())
                plot->plotLayout()->setSpacing(5);
            plot->setProperty("_toriLinkedTopTitleSpacing", QVariant());
        }
        QwtText pTitle = plot->title();
        QString cleanPlotTitle = pTitle.text();
        if (!cleanPlotTitle.trimmed().isEmpty() && !titleFnt.bold()
            && (pTitle.font().bold() || cleanPlotTitle.contains(kBoldTagRx))
            && !presetBoldDropped.contains(tr("graph title")))
            presetBoldDropped << tr("graph title");
        cleanPlotTitle.remove(kBoldTagRx);
        pTitle.setText(cleanPlotTitle);
        pTitle.setFont(titleFnt);
        plot->setTitle(pTitle);

        if (isIsijFormat && !isInset) {
            gr->setSlashUnitsInNames(true);
            gr->setAxisUnitFormat(Column::UnitFormat::ISIJSlash);
            gr->refreshAutoAxisTitlesFromColumns();
        }

        auto formatPresetAxisTitle = [](const QString &rawIn, bool toISIJSlash) -> QString {
            QString s = rawIn;
            static const QString kNoWrapOpen = QStringLiteral("<span style=\"white-space:nowrap;\">");
            static const QString kNoWrapClose = QStringLiteral("</span>");
            while (s.startsWith(kNoWrapOpen, Qt::CaseInsensitive)
                   && s.endsWith(kNoWrapClose, Qt::CaseInsensitive)
                   && s.size() >= kNoWrapOpen.size() + kNoWrapClose.size()) {
                s = s.mid(kNoWrapOpen.size(),
                          s.size() - kNoWrapOpen.size() - kNoWrapClose.size());
            }
            if (s.trimmed().isEmpty())
                return s;

            if (s.contains(QLatin1Char('^')) || s.contains(QLatin1Char('_'))) {
                static const QRegularExpression kHtmlSplitRx(QStringLiteral("(<[^>]+>)"));
                static const QRegularExpression kBrSupRx(QStringLiteral("\\^\\{([^}]+)\\}"));
                static const QRegularExpression kBrSubRx(QStringLiteral("_\\{([^}]+)\\}"));
                static const QRegularExpression kPlSupRx(QStringLiteral(
                        "([A-Za-z0-9\\)\\]\\x{0370}-\\x{03FF}\\x{00B0}\\x{00C5}])\\^([+\\-\\x{2212}]?\\d+(?:[./]\\d+)?)"));
                static const QRegularExpression kLog10Rx(QStringLiteral("\\blog_10\\b"));
                static const QRegularExpression kSymSubRx(QStringLiteral(
                        "(?<![A-Za-z0-9\\x{0370}-\\x{03FF}])([A-Za-z\\x{0370}-\\x{03FF}])_([A-Za-z0-9+\\-]{1,4}(?:\\.\\d+)?)(?![A-Za-z0-9_])"));

                QString rebuilt;
                rebuilt.reserve(s.size() + 24);
                int subD = 0, supD = 0, pos = 0;
                auto xform = [&](QString ch) -> QString {
                    if (subD > 0 || supD > 0 || ch.isEmpty())
                        return ch;
                    ch.replace(kBrSupRx, QStringLiteral("<sup>\\1</sup>"));
                    ch.replace(kBrSubRx, QStringLiteral("<sub>\\1</sub>"));
                    ch.replace(kPlSupRx, QStringLiteral("\\1<sup>\\2</sup>"));
                    ch.replace(kLog10Rx, QStringLiteral("log<sub>10</sub>"));
                    ch.replace(kSymSubRx, QStringLiteral("\\1<sub>\\2</sub>"));
                    return ch;
                };
                auto it = kHtmlSplitRx.globalMatch(s);
                while (it.hasNext()) {
                    const QRegularExpressionMatch m = it.next();
                    if (m.capturedStart() > pos)
                        rebuilt += xform(s.mid(pos, m.capturedStart() - pos));
                    const QString tag = m.captured(1);
                    const QString tl = tag.toLower();
                    if (tl.startsWith(QLatin1String("<sub")) && !tl.endsWith(QLatin1String("/>")))
                        ++subD;
                    else if (tl.startsWith(QLatin1String("</sub")) && subD > 0)
                        --subD;
                    else if (tl.startsWith(QLatin1String("<sup"))
                             && !tl.endsWith(QLatin1String("/>")))
                        ++supD;
                    else if (tl.startsWith(QLatin1String("</sup")) && supD > 0)
                        --supD;
                    rebuilt += tag;
                    pos = m.capturedEnd();
                }
                if (pos < s.size())
                    rebuilt += xform(s.mid(pos));
                static const QRegularExpression kPostTagSubRx(
                        QStringLiteral(
                                "(</\\s*i\\s*>)_([A-Za-z0-9+\\-]{1,4}(?:\\.\\d+)?)(?![A-Za-z0-9_])"),
                        QRegularExpression::CaseInsensitiveOption);
                static const QRegularExpression kPostTagSupRx(
                        QStringLiteral(
                                "(</\\s*(?:i|sub)\\s*>)\\^([+\\-\\x{2212}]?\\d+(?:[./]\\d+)?)"),
                        QRegularExpression::CaseInsensitiveOption);
                rebuilt.replace(kPostTagSubRx, QStringLiteral("\\1<sub>\\2</sub>"));
                rebuilt.replace(kPostTagSupRx, QStringLiteral("\\1<sup>\\2</sup>"));
                s = rebuilt;
            }

            if (toISIJSlash)
                s = Graph::slashUnitInTitle(s);
            return s;
        };

        const int insetPt = isSlidePreset ? 14 : 8;
        const bool applyPresetTitleFmt = !isInset && (isIsijFormat || isSlidePreset);
        for (int a = 0; a < QwtPlot::axisCnt; ++a) {
            QFont useTick = isInset ? QFont(fontFam, insetPt, QFont::Normal, false) : tickFnt;
            useTick.setHintingPreference(QFont::PreferNoHinting);
            QFont useTitle = isInset ? QFont(fontFam, insetPt, QFont::Normal, false) : titleFnt;
            useTitle.setHintingPreference(QFont::PreferNoHinting);
            if (!useTitle.bold() && !gr->axisTitle(a).trimmed().isEmpty()
                && (gr->axisTitleFont(a).bold() || gr->axisTitle(a).contains(kBoldTagRx))
                && !presetBoldDropped.contains(tr("axis title")))
                presetBoldDropped << tr("axis title");
            gr->setAxisFont(a, useTick);
            gr->setAxisTitleFont(a, useTitle);
            if (QwtScaleWidget *sw = plot->axisWidget(a)) {
                const double pt = (useTick.pointSizeF() > 0.0) ? useTick.pointSizeF() : 12.0;
                sw->setSpacing(qMax(8, qRound(pt * 0.45)));
            }
            QString rawTitle = gr->axisTitle(a);
            QString nextAxisTitle = rawTitle;
            nextAxisTitle.remove(kBoldTagRx);
            if (applyPresetTitleFmt) {
                nextAxisTitle = formatPresetAxisTitle(nextAxisTitle, isIsijFormat);
            }
            if (nextAxisTitle != rawTitle) {
                const bool wasAuto = gr->isAxisTitleAuto(a);
                gr->setAxisTitleAuto(a, false);
                gr->setAxisTitle(a, nextAxisTitle);
                gr->setAxisTitleAuto(a, wasAuto);
                gr->setAxisTitleFont(a, useTitle);
            }
        }

        for (QwtPlotItem *it : plot->itemList()) {
            if (it && it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
                Spectrogram *sp = static_cast<Spectrogram *>(it);
                if (applyPresetTitleFmt) {
                    QString cbT = sp->colorBarTitle();
                    if (cbT.trimmed().isEmpty() && sp->hasColorScale())
                        cbT = gr->axisTitle(sp->colorScaleAxis());
                    if (!cbT.trimmed().isEmpty()) {
                        cbT.remove(kBoldTagRx);
                        const QString fmtCbT = formatPresetAxisTitle(cbT, isIsijFormat);
                        if (fmtCbT != sp->colorBarTitle())
                            sp->setColorBarTitle(fmtCbT);
                    }
                }
                sp->enforceColorBarArialFont();
                if (sp->hasColorScale()) {
                    QFont useCbTitle =
                            isInset ? QFont("Arial", insetPt, QFont::Normal, false) : titleFnt;
                    useCbTitle.setHintingPreference(QFont::PreferNoHinting);
                    gr->setAxisTitleFont(sp->colorScaleAxis(), useCbTitle);
                }
                if (gr->isPoleFigurePlot())
                    sp->syncColorScale();
            }
        }
        if (DataCurve *pcm = gr->pointColorMapCurve()) {
            if (applyPresetTitleFmt) {
                DataCurve::PointColorMap pm = pcm->pointColorMap();
                QString cbT = pm.colorBarTitle;
                if (cbT.trimmed().isEmpty())
                    cbT = gr->axisTitle(QwtPlot::yRight);
                if (!cbT.trimmed().isEmpty()) {
                    cbT.remove(kBoldTagRx);
                    const QString fmtCbT = formatPresetAxisTitle(cbT, isIsijFormat);
                    if (fmtCbT != pm.colorBarTitle) {
                        pm.colorBarTitle = fmtCbT;
                        pcm->setPointColorMap(pm);
                    }
                }
            }
            gr->syncPointColorBar();
            QFont useCbTitle = isInset ? QFont("Arial", insetPt, QFont::Normal, false) : titleFnt;
            useCbTitle.setHintingPreference(QFont::PreferNoHinting);
            gr->setAxisTitleFont(QwtPlot::yRight, useCbTitle);
        }

        gr->setTextMarkerDefaults(legFrame, legFnt, QColor(Qt::black), legBg);
        const QVector<int> txtKeys = gr->textMarkerKeys();
        for (int k = 0; k < txtKeys.size(); ++k) {
            Legend *mrk = gr->textMarker(txtKeys[k]);
            if (!mrk)
                continue;
            const QString rawMrkText = mrk->text();
            const QString trimmedMrkText = rawMrkText.trimmed();
            const bool isCurveLegend = (mrk == gr->legend()
                                        || rawMrkText.contains(QLatin1String("\\c{"))
                                        || rawMrkText.contains(QLatin1String("\\p{")));
            const bool isPanelLabel = kPanelLabelMarkerRx.match(trimmedMrkText).hasMatch();
            const bool isFitCallout = isFitCalloutText(trimmedMrkText);
            const bool isSigLabel = !isCurveLegend && !isPanelLabel && !isFitCallout
                    && (trimmedMrkText == QLatin1String("*")
                        || trimmedMrkText == QLatin1String("**")
                        || trimmedMrkText == QLatin1String("***")
                        || trimmedMrkText == QLatin1String("****")
                        || trimmedMrkText.compare(QLatin1String("ns"), Qt::CaseInsensitive) == 0
                        || trimmedMrkText.startsWith(QLatin1String("p="), Qt::CaseInsensitive)
                        || trimmedMrkText.startsWith(QLatin1String("p "), Qt::CaseInsensitive)
                        || trimmedMrkText.startsWith(QLatin1String("<i>p</i>"),
                                                     Qt::CaseInsensitive));
            const QFont mf = mrk->font();
            const bool mrkWasBold = mf.bold();
            const double curPt = mf.pointSizeF() > 0.0
                    ? mf.pointSizeF()
                    : (mf.pointSize() > 0 ? double(mf.pointSize()) : 0.0);
            const double maxAutoScalePt = isSlidePreset ? 14.0 : 12.0;
            const bool shouldApplyLegFnt = !isSigLabel
                    && (isCurveLegend || isPanelLabel || isFitCallout || mrk->isAnchored()
                        || (curPt > 0.0 && curPt <= maxAutoScalePt + 1e-6));
            if (isSigLabel) {
                QFont sigFnt = legFnt;
                const double baseLegPt = legFnt.pointSizeF() > 0.0
                        ? legFnt.pointSizeF()
                        : (legFnt.pointSize() > 0 ? double(legFnt.pointSize()) : 9.0);
                sigFnt.setPointSizeF(
                        qBound(8.0, baseLegPt - (isSlidePreset ? 4.0 : 0.0), 16.0));
                sigFnt.setBold(false);
                sigFnt.setHintingPreference(QFont::PreferNoHinting);
                mrk->setFont(sigFnt);
            } else if (shouldApplyLegFnt) {
                mrk->setFont(legFnt);
            } else {
                QFont customFnt = mrk->font();
                customFnt.setFamily(fontFam);
                customFnt.setBold(false);
                customFnt.setHintingPreference(QFont::PreferNoHinting);
                mrk->setFont(customFnt);
            }
            if (mrkWasBold && !mrk->font().bold()) {
                const QString where = isCurveLegend ? tr("legend") : tr("annotation");
                if (!presetBoldDropped.contains(where))
                    presetBoldDropped << where;
            }
            // A label coloured like the line or arrow it names keeps that colour.
            const bool namesByColor = mrk->isAnchored() && mrk->textColor().lightness() > 60;
            if (isCurveLegend || (mrk->textColor().lightness() <= 200 && !namesByColor)) {
                if (mrk->textColor().rgb() != QColor(Qt::black).rgb())
                    presetTextColorReset = true;
                mrk->setTextColor(QColor(Qt::black));
            }
            if (isCurveLegend) {
                mrk->setFrameStyle(legFrame);
                mrk->setBackgroundColor(legBg);
            }
        }

        // E2: the preset's curve width / symbol size are set values (so switching presets can
        // also make lines thinner again). Curves the user adjusted by hand keep their values: a
        // value counts as "managed" only if it equals the app default or some preset's value.
        for (int cIdx = 0; cIdx < gr->curves(); ++cIdx) {
            QwtPlotCurve *c = gr->curve(cIdx);
            if (!c)
                continue;
            const bool isFilledType = dynamic_cast<QwtBarCurve *>(c) != nullptr
                    || dynamic_cast<QwtHistogram *>(c) != nullptr
                    || dynamic_cast<BoxCurve *>(c) != nullptr
                    || dynamic_cast<QwtPieCurve *>(c) != nullptr
                    || dynamic_cast<QwtErrorPlotCurve *>(c) != nullptr
                    || c->rtti() != QwtPlotItem::Rtti_PlotCurve;
            QPen pen = c->pen();
            if (isFilledType) {
                // Bar/box outlines and error bars keep their own widths, except that very thin
                // outlines are still raised to 1 px on slides.
                if (pen.style() != Qt::NoPen && isSlidePreset && pen.widthF() < 1.0) {
                    pen.setWidth(1);
                    c->setPen(pen);
                }
            } else if (pen.style() != Qt::NoPen
                       && isPresetManagedValue(pen.widthF(), managedCurveWidths)) {
                pen.setWidthF(targetCurveWidth);
                c->setPen(pen);
            }
            if (!isFilledType && minSymSize > 0 && c->symbol().style() != QwtSymbol::NoSymbol) {
                QwtSymbol sym = c->symbol();
                if (sym.size().width() == sym.size().height()
                    && isPresetManagedValue(double(sym.size().width()), managedSymbolSizes)) {
                    sym.setSize(QSize(minSymSize, minSymSize));
                }
                if (isSlidePreset) {
                    QPen sp = sym.pen();
                    if (sp.widthF() < 2.0)
                        sp.setWidthF(2.0);
                    sym.setPen(sp);
                }
                c->setSymbol(sym);
            }
        }
        const bool isLabSlidePreset =
                (spec.id.compare(QLatin1String("lab_slide_83mm"), Qt::CaseInsensitive) == 0
                 || spec.slidePastePercent > 100.0
                 || (!isInset && spec.pageWidthMm > 0.0 && spec.pageWidthMm <= 100.0
                     && spec.tickLabelPt >= 12.0));
        const bool tickPresetWideScope = (isIsijFormat || isSlidePreset || isInset);
        if ((tickPresetWideScope || isLabSlidePreset)
            && !isLinkedOverlay && !gr->isTernaryPlot() && !gr->isPolarPlot()
            && !gr->isPoleFigurePlot() && !gr->isPiePlot()) {
            plot->updateAxes();
            for (int a = 0; a < QwtPlot::axisCnt; ++a) {
                if (!tickPresetWideScope && a != QwtPlot::xBottom)
                    continue;
                if (gr->isAxisUserLocked(a))
                    continue;
                if (gr->hasColorScaleOnAxis(a) || gr->hasWeibullProbabilityAxis(a)
                    || gr->hasCustomTickLabels(a)) {
                    if (gr->hasWeibullProbabilityAxis(a) || gr->hasCustomTickLabels(a))
                        gr->updateSecondaryAxis(a);
                    continue;
                }
                if (const QwtTextScaleDraw *tsd =
                            dynamic_cast<const QwtTextScaleDraw *>(plot->axisScaleDraw(a))) {
                    const QMap<int, QString> catMap = tsd->labelsMap();
                    if (!tickPresetWideScope && a == QwtPlot::xBottom && mayTiltLabels(gr)
                        && catMap.size() >= 3) {
                        const QFontMetrics cfm(gr->axisFont(a));
                        int sumCatW = 0;
                        for (auto it = catMap.constBegin(); it != catMap.constEnd(); ++it)
                            sumCatW += cfm.horizontalAdvance(it.value()) + 8;
                        const int estW = (plot->plotLayout()
                                          && plot->plotLayout()->canvasRect().width() >= 80)
                                ? plot->plotLayout()->canvasRect().width()
                                : qMax(140, qRound(0.70 * qMax(160, canvas ? canvas->width() : 321)));
                        if (sumCatW > qRound(0.84 * double(estW)))
                            gr->tiltCategoryLabels(QwtPlot::xBottom);
                        continue;
                    }
                    plot->setAxisMaxMinor(a, 0);
                    gr->plotWidget()->setMinorTicksType(a, ScaleDraw::None);
                    if (!catMap.isEmpty()) {
                        const double minKey = double(catMap.firstKey());
                        const double maxKey = double(catMap.lastKey());
                        double cLo = minKey - 0.5;
                        double cHi = maxKey + 0.5;
                        if (gr->isAxisUserLocked(a)) {
                            if (const QwtScaleDiv *curDiv = plot->axisScaleDiv(a)) {
                                const double curLo = qMin(curDiv->lowerBound(), curDiv->upperBound());
                                const double curHi = qMax(curDiv->lowerBound(), curDiv->upperBound());
                                if (std::isfinite(curLo) && std::isfinite(curHi) && curHi > curLo
                                    && curLo >= minKey - 1.5 && curLo <= minKey
                                    && curHi >= maxKey && curHi <= maxKey + 4.5) {
                                    cLo = qMin(cLo, curLo);
                                    cHi = qMax(cHi, curHi);
                                }
                            }
                        }
                        QwtValueList catMaj;
                        for (auto it = catMap.constBegin(); it != catMap.constEnd(); ++it)
                            catMaj += double(it.key());
                        plot->setAxisMaxMajor(a, qMax(8, catMap.size() + 2));
                        gr->setCategoryScale(a, catMaj, cLo, cHi);
                        if (a == QwtPlot::xBottom && mayTiltLabels(gr)
                            && catMap.size() >= 3) {
                            const QFontMetrics cfm(gr->axisFont(QwtPlot::xBottom));
                            int sumCatW = 0;
                            for (auto it = catMap.constBegin(); it != catMap.constEnd(); ++it)
                                sumCatW += cfm.horizontalAdvance(it.value()) + 8;
                            const int estW = (plot->plotLayout()
                                              && plot->plotLayout()->canvasRect().width() >= 80)
                                    ? plot->plotLayout()->canvasRect().width()
                                    : qMax(140,
                                           qRound(0.70 * qMax(160, canvas ? canvas->width() : 321)));
                            if (sumCatW > qRound(0.84 * double(estW)))
                                gr->tiltCategoryLabels(QwtPlot::xBottom);
                        }
                        const int opp = (a == QwtPlot::xBottom) ? QwtPlot::xTop
                                : (a == QwtPlot::yLeft)         ? QwtPlot::yRight
                                                                : -1;
                        if (opp >= 0 && !gr->plotWidget()->hasVisibleItemOnAxis(opp)
                            && !gr->hasColorScaleOnAxis(opp)
                            && !gr->hasWeibullProbabilityAxis(opp)
                            && !gr->hasCustomTickLabels(opp)) {
                            gr->plotWidget()->setMinorTicksType(opp, ScaleDraw::None);
                            gr->plotWidget()->setMajorTicksType(opp, ScaleDraw::None);
                        }
                    }
                    continue;
                }
                const int insetMaj =
                        (a == QwtPlot::xBottom || a == QwtPlot::xTop) ? 2 : 3;
                if ((a == QwtPlot::xTop || a == QwtPlot::yRight)
                    && !gr->plotWidget()->hasVisibleItemOnAxis(a)) {
                    if (isInset) {
                        plot->setAxisMaxMajor(a, insetMaj);
                        plot->setAxisMaxMinor(a, 1);
                    }
                    continue;
                }
                if (gr->isAxisUserLocked(a))
                    continue;
                const QwtScaleEngine *se = plot->axisScaleEngine(a);
                const QwtScaleDiv *sd = plot->axisScaleDiv(a);
                if (!se || !sd)
                    continue;
                const bool isLog = Plot::isLog10ScaleEngine(se);
                const bool isInv = se->testAttribute(QwtScaleEngine::Inverted);
                const int targetMinTicks = isInset ? 1 : (isLog ? 8 : 1);
                const int maxMinInt = isInset ? 2 : (isLog ? 9 : 2);
                const double lo = qMin(sd->lowerBound(), sd->upperBound());
                const double hi = qMax(sd->lowerBound(), sd->upperBound());
                const QwtValueList majTicks = sd->ticks(QwtScaleDiv::MajorTick);
                if (!tickPresetWideScope) {
                    if (isLog || !(hi > lo) || !std::isfinite(lo) || !std::isfinite(hi)
                        || gr->axisBreak(a).enabled)
                        continue;
                } else {
                    const QwtScaleDiv divBefore = *sd;
                    if (isInset)
                        plot->setAxisMaxMajor(a, insetMaj);
                    plot->setAxisMaxMinor(a, targetMinTicks);

                    if (gr->axisBreak(a).enabled) {
                        // A new tick count invalidates the scale division (0..0), and Qwt then
                        // falls back to its default 0..1000; setAxisBreak() needs the range.
                        plot->setAxisScaleDiv(a, divBefore);
                        gr->setAxisBreak(a, gr->axisBreak(a));
                        continue;
                    }

                    if (!(hi > lo) || !std::isfinite(lo) || !std::isfinite(hi))
                        continue;
                }

                const int physEstCanvasW = (spec.pageWidthMm > 0.0)
                        ? qMax(100, qRound((isSquarePagePreset ? 0.70 : 0.72)
                                           * (pageW / double(qMax(1, panelCols)))
                                           * screenPxPerMm()))
                        : 0;
                const int layoutCanvasW =
                        (plot->plotLayout() && plot->plotLayout()->canvasRect().width() >= 80)
                        ? plot->plotLayout()->canvasRect().width()
                        : qMax(140, qRound(0.70 * qMax(160, canvas ? canvas->width() : 321)));
                const int estCanvasW =
                        (physEstCanvasW > 0) ? qMin(layoutCanvasW, physEstCanvasW) : layoutCanvasW;

                auto measureTickListWidthPx = [&](const QwtValueList &ticksList) -> int {
                    const QFontMetrics tfm(gr->axisFont(a));
                    int sumW = 0;
                    for (int ti = 0; ti < ticksList.size(); ++ti) {
                        const QString lbl = plot->axisScaleDraw(a)
                                ? axisValueText(plot->axisScaleDraw(a), ticksList[ti])
                                : QString::number(ticksList[ti], 'g', 6);
                        sumW += tfm.horizontalAdvance(lbl) + 4;
                    }
                    return sumW;
                };

                bool crowdedHorizTicks = false;
                if (!isInset && !isLog && a == QwtPlot::xBottom && majTicks.size() >= 4) {
                    if (measureTickListWidthPx(majTicks) > qRound(0.90 * double(estCanvasW)))
                        crowdedHorizTicks = true;
                }
                if (!tickPresetWideScope) {
                    if (!crowdedHorizTicks)
                        continue;
                    plot->setAxisMaxMinor(a, targetMinTicks);
                }

                int maj = plot->axisMaxMajor(a);
                if (isInset)
                    maj = insetMaj;
                else if (isSlidePreset || crowdedHorizTicks)
                    maj = qMin(maj, crowdedHorizTicks ? 4 : 5);
                double step = isInset ? 0.0 : gr->axisStep(a);
                if (!isInset && step <= 0.0 && !isLog && majTicks.size() >= 2) {
                    if (!((isSlidePreset && majTicks.size() > 6)
                          || crowdedHorizTicks))
                        step = std::fabs(majTicks[1] - majTicks[0]);
                }

                QwtScaleEngine *newEng = isLog
                        ? static_cast<QwtScaleEngine *>(new QwtLog10ScaleEngine())
                        : static_cast<QwtScaleEngine *>(new QwtLinearScaleEngine());
                QwtScaleDiv newDiv =
                        newEng->divideScale(lo, hi, maj, maxMinInt, isLog ? 0.0 : step);
                if (!isInset && !isLog && a == QwtPlot::xBottom && crowdedHorizTicks) {
                    // One label gives no scale: at least two ticks stay, dates break into lines.
                    while (step <= 0.0 && maj < 5
                           && newDiv.ticks(QwtScaleDiv::MajorTick).size() < 2)
                        newDiv = newEng->divideScale(lo, hi, ++maj, maxMinInt, 0.0);
                    while (maj > 2 && newDiv.ticks(QwtScaleDiv::MajorTick).size() >= 3
                           && measureTickListWidthPx(newDiv.ticks(QwtScaleDiv::MajorTick))
                                   > qRound(0.90 * double(estCanvasW))) {
                        const QwtScaleDiv fewer =
                                newEng->divideScale(lo, hi, maj - 1, maxMinInt, 0.0);
                        if (fewer.ticks(QwtScaleDiv::MajorTick).size() < 2)
                            break;
                        --maj;
                        step = 0.0;
                        newDiv = fewer;
                    }
                }
                if (!isLog && targetMinTicks == 1
                    && newDiv.ticks(QwtScaleDiv::MinorTick).isEmpty()
                    && newDiv.ticks(QwtScaleDiv::MediumTick).isEmpty()) {
                    const QwtValueList newMaj = newDiv.ticks(QwtScaleDiv::MajorTick);
                    if (newMaj.size() >= 2) {
                        const double s = std::fabs(newMaj[1] - newMaj[0]);
                        const double half = 0.5 * s;
                        const double dLo = qMin(newDiv.lowerBound(), newDiv.upperBound());
                        const double dHi = qMax(newDiv.lowerBound(), newDiv.upperBound());
                        const double eps = 1e-9 * s;
                        double fM = newMaj.first();
                        double lM = newMaj.last();
                        if (fM > lM)
                            qSwap(fM, lM);
                        QwtValueList mids;
                        if (fM - half >= dLo - eps)
                            mids += (fM - half);
                        for (int mi = 0; mi + 1 < newMaj.size(); ++mi) {
                            const double mv = 0.5 * (newMaj[mi] + newMaj[mi + 1]);
                            if (mv >= dLo - eps && mv <= dHi + eps)
                                mids += mv;
                        }
                        if (lM + half <= dHi + eps)
                            mids += (lM + half);
                        if (!mids.isEmpty())
                            newDiv.setTicks(QwtScaleDiv::MediumTick, mids);
                    }
                }
                if (isInv) {
                    newEng->setAttribute(QwtScaleEngine::Inverted);
                    newDiv.invert();
                }
                // Keep the major-tick cap the division above used (slide presets: at most 5) as
                // the axis' max-major count, so re-dividing the range (autoscale on the next
                // updatePlot, the pptx OLE export, saving/reopening, cloning) gives the same ticks.
                if (!isLog && maj != plot->axisMaxMajor(a))
                    plot->setAxisMaxMajor(a, maj);
                plot->setAxisScale(a, isInv ? hi : lo, isInv ? lo : hi, isLog ? 0.0 : step);
                plot->setAxisScaleEngine(a, newEng);
                plot->setAxisScaleDiv(a, newDiv);
            }
            gr->updateSecondaryAxis(QwtPlot::xTop);
            gr->updateSecondaryAxis(QwtPlot::yRight);
            gr->syncChildLinkedLayers();
        }

        plot->updateLayout();
        plot->replot();
    }

    // The room beside the frame has to be that of the legend in its new font.
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = qobject_cast<Graph *>(graphsList.at(i));
        if (gr && gr->plotWidget() && gr->plotWidget()->property("_outsideRightMargin").toInt() > 0)
            gr->placeLegendAnchor(Graph::LegendOutsideRight);
    }

    if (isSquarePagePreset)
        applySquareCanvasFrame70Percent();
    else
        fitLayersToPage();

    auto syncPresetLinkedTopTitleSpacing = [&](bool preserveFrames) -> bool {
        bool anyAdjusted = false;
        const int reqClear = std::max(8, qRound(8.0 * std::max(0.25, d_page_zoom)));
        for (int k = 0; k < graphsList.count(); ++k) {
            Graph *pg = qobject_cast<Graph *>(graphsList.at(k));
            if (!pg || pg->isHidden() || pg->linkedParentLayer() || d_inset_specs.contains(pg))
                continue;
            Plot *pPlot = pg->plotWidget();
            if (!pPlot || !pPlot->plotLayout())
                continue;
            const bool hasTitle = !pPlot->title().text().trimmed().isEmpty();
            int childTopAboveCanvas = 0;
            if (hasTitle) {
                for (int ck = 0; ck < graphsList.count(); ++ck) {
                    Graph *ch = qobject_cast<Graph *>(graphsList.at(ck));
                    if (!ch || ch == pg || ch->isHidden() || ch->linkedParentLayer() != pg)
                        continue;
                    Plot *cPlot = ch->plotWidget();
                    if (!cPlot || !cPlot->plotLayout() || !cPlot->axisEnabled(QwtPlot::xTop))
                        continue;
                    QwtScaleWidget *cSw = cPlot->axisWidget(QwtPlot::xTop);
                    if (!cSw || cSw->isHidden())
                        continue;
                    const bool hasTopLabels = cSw->scaleDraw()
                            && cSw->scaleDraw()->hasComponent(QwtAbstractScaleDraw::Labels);
                    const bool hasTopTitle = !ch->axisTitle(QwtPlot::xTop).trimmed().isEmpty();
                    if (!hasTopLabels && !hasTopTitle)
                        continue;
                    cPlot->updateLayout();
                    QResizeEvent re(cSw->size(), cSw->size());
                    QCoreApplication::sendEvent(cSw, &re);
                    const QRect cCanvas = cPlot->plotLayout()->canvasRect();
                    if (cCanvas.isValid() && !cSw->geometry().isEmpty()) {
                        childTopAboveCanvas = std::max(
                                childTopAboveCanvas, cCanvas.top() - cSw->geometry().top());
                    }
                }
            }
            if (!hasTitle || childTopAboveCanvas <= 0)
                continue;
            const QRect savedFrame = preserveFrames ? layerFrameRect(pg) : QRect();
            pPlot->updateLayout();
            const QRect pCanvas = pPlot->plotLayout()->canvasRect();
            const int curSpacing = pPlot->plotLayout()->spacing();
            const QwtTextLabel *tl = pPlot->titleLabel();
            const int pTitleBottom =
                    (tl && !tl->isHidden()) ? (tl->y() + tl->height()) : pCanvas.top();
            const int pNonSpacingTop = std::max(0, (pCanvas.top() - pTitleBottom) - curSpacing);
            const int neededSpacing =
                    std::max(5, childTopAboveCanvas - pNonSpacingTop + reqClear + 4);
            if (curSpacing != neededSpacing
                || !pPlot->property("_toriLinkedTopTitleSpacing").isValid()) {
                pPlot->plotLayout()->setSpacing(neededSpacing);
                pPlot->setProperty("_toriLinkedTopTitleSpacing", true);
                if (preserveFrames && savedFrame.isValid())
                    setLayerFrameRect(pg, savedFrame);
                else
                    pPlot->updateLayout();
                anyAdjusted = true;
            }
        }
        return anyAdjusted;
    };

    if (syncPresetLinkedTopTitleSpacing(false)) {
        if (isSquarePagePreset)
            applySquareCanvasFrame70Percent();
        else
            fitLayersToPage();
    }

    {
        bool anyPostRotated = false;
        for (int i = 0; i < graphsList.count(); ++i) {
            Graph *gr = (Graph *)graphsList.at(i);
            if (!gr || !gr->plotWidget() || d_inset_specs.contains(gr) || gr->linkedParentLayer()
                || gr->isTernaryPlot() || gr->isPolarPlot() || gr->isPoleFigurePlot()
                || gr->isPiePlot())
                continue;
            Plot *pl = gr->plotWidget();
            pl->updateLayout();
            if (const QwtTextScaleDraw *xCatSd = dynamic_cast<const QwtTextScaleDraw *>(
                        pl->axisScaleDraw(QwtPlot::xBottom))) {
                const QMap<int, QString> cMap = xCatSd->labelsMap();
                if (cMap.size() >= 2 && mayTiltLabels(gr)) {
                    const QFontMetrics xfm(gr->axisFont(QwtPlot::xBottom));
                    const int minGapPx = qMax(10, xfm.height() / 2);
                    int sumW = 0;
                    int maxItemW = 0;
                    for (auto it = cMap.constBegin(); it != cMap.constEnd(); ++it) {
                        const int w = xfm.horizontalAdvance(it.value());
                        sumW += w + minGapPx;
                        maxItemW = qMax(maxItemW, w);
                    }
                    const int finalCw = qMax(60, pl->plotLayout()->canvasRect().width());
                    const int slotW = finalCw / qMax(1, cMap.size());
                    if (sumW > qRound(0.82 * double(finalCw)) || maxItemW + minGapPx > slotW) {
                        gr->tiltCategoryLabels(QwtPlot::xBottom);
                        pl->updateLayout();
                        anyPostRotated = true;
                    }
                }
            }
        }
        d_keep_label_angles = false;
        for (Graph *gr : layersList())
            anyPostRotated = (gr && gr->fitCategoryLabels()) || anyPostRotated;
        if (anyPostRotated) {
            if (isSquarePagePreset)
                applySquareCanvasFrame70Percent();
            else
                fitLayersToPage();
        }
    }

    {
        // E2: axis titles keep the point size given by the preset. A title wider than its axis
        // is reported (status bar + lastStylePresetWarnings()) instead of being silently
        // wrapped onto two lines or shrunk.
        for (int i = 0; i < graphsList.count(); ++i) {
            Graph *gr = (Graph *)graphsList.at(i);
            if (!gr || !gr->plotWidget() || d_inset_specs.contains(gr) || gr->linkedParentLayer()
                || gr->isTernaryPlot() || gr->isPolarPlot() || gr->isPoleFigurePlot()
                || gr->isPiePlot())
                continue;
            Plot *pl = gr->plotWidget();
            pl->updateLayout();
            const QRect cr = pl->plotLayout()->canvasRect();
            for (int a = 0; a < QwtPlot::axisCnt; ++a) {
                if (!pl->axisEnabled(a))
                    continue;
                const int spanPx =
                        (a == QwtPlot::xBottom || a == QwtPlot::xTop) ? cr.width() : cr.height();
                if (spanPx < 50)
                    continue;
                const QwtText curQt = pl->axisTitle(a);
                if (curQt.text().trimmed().isEmpty())
                    continue;
                if (curQt.textSize().width() <= spanPx - 6)
                    continue;
                QString plain = curQt.text();
                plain.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
                const QFont tf = gr->axisTitleFont(a);
                const double pt = (tf.pointSizeF() > 0.0) ? tf.pointSizeF() : double(tf.pointSize());
                d_last_preset_warnings << tr("Axis title \"%1\" is wider than the axis at %2 pt "
                                             "(size kept; shorten the title or enlarge the page).")
                                                  .arg(plain.trimmed())
                                                  .arg(pt, 0, 'g', 3);
            }
        }
        {
            QStringList tickCountAxes;
            QStringList rotatedAxes;
            for (const PresetTickBefore &tb : presetTicksBefore) {
                Graph *gr = tb.graph.data();
                if (!gr || !gr->plotWidget())
                    continue;
                for (int a = 0; a < QwtPlot::axisCnt; ++a) {
                    if (!gr->plotWidget()->axisEnabled(a))
                        continue;
                    const QString axisName = (a == QwtPlot::xBottom || a == QwtPlot::xTop)
                            ? tr("X axis")
                            : tr("Y axis");
                    if (gr->plotWidget()->axisMaxMajor(a) != tb.maxMajor[a]
                        && !tickCountAxes.contains(axisName))
                        tickCountAxes << axisName;
                    if (gr->labelsRotation(a) != tb.rotation[a] && !rotatedAxes.contains(axisName))
                        rotatedAxes << axisName;
                }
            }
            if (!tickCountAxes.isEmpty())
                d_last_preset_warnings
                        << tr("The preset changed the number of ticks on the %1 to fit the "
                              "frame. Change it back in the axis settings if needed.")
                                   .arg(tickCountAxes.join(tr(", ")));
            if (!rotatedAxes.isEmpty())
                d_last_preset_warnings
                        << tr("The preset tilted the tick numbers on the %1 so that the "
                              "category names do not overlap.")
                                   .arg(rotatedAxes.join(tr(", ")));
            if (!presetBoldDropped.isEmpty())
                d_last_preset_warnings
                        << tr("The preset removed bold from the %1.")
                                   .arg(presetBoldDropped.join(tr(", ")));
            if (presetTextColorReset)
                d_last_preset_warnings
                        << tr("The preset set the text color of the legend and annotations to "
                              "black.");
        }
        if (!d_last_preset_warnings.isEmpty()) {
            if (ApplicationWindow *wApp = findMultiLayerApp(this)) {
                if (wApp->statusBar())
                    wApp->statusBar()->showMessage(
                            d_last_preset_warnings.join(QStringLiteral("  ")), 12000);
            }
        }
    }

    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (!gr || !gr->plotWidget())
            continue;
        const bool isInset = d_inset_specs.contains(gr);
        const bool isLinkedOverlay = (gr->linkedParentLayer() != nullptr);
        if (!isInset && !isLinkedOverlay && !gr->isTernaryPlot() && !gr->isPolarPlot()
            && !gr->isPoleFigurePlot() && !gr->isPiePlot()) {
            Plot *pl = gr->plotWidget();
            pl->updateLayout();
            const QVector<int> lineKeys = gr->lineMarkerKeys();
            const QVector<int> txtKeys = gr->textMarkerKeys();
            if (!lineKeys.isEmpty() && !txtKeys.isEmpty()) {
                int maxSigBoxH = 0;
                for (int tid : txtKeys) {
                    Legend *tm = gr->textMarker(tid);
                    if (!tm || tm == gr->legend() || !tm->isVisible())
                        continue;
                    const QString st = tm->text().trimmed();
                    const bool isSig = (st == QLatin1String("*") || st == QLatin1String("**")
                                        || st == QLatin1String("***")
                                        || st == QLatin1String("****")
                                        || st.compare(QLatin1String("ns"), Qt::CaseInsensitive) == 0
                                        || st.startsWith(QLatin1String("p="), Qt::CaseInsensitive)
                                        || st.startsWith(QLatin1String("p "), Qt::CaseInsensitive)
                                        || st.startsWith(QLatin1String("<i>p</i>"),
                                                         Qt::CaseInsensitive));
                    if (tm->isAnchored()
                        && tm->objectAnchor().kind == Legend::ObjectAnchor::Bracket) {
                        maxSigBoxH = qMax(maxSigBoxH, tm->filledRect().height());
                    } else if (isSig) {
                        QwtText qt(st);
                        qt.setFont(tm->font());
                        maxSigBoxH = qMax(maxSigBoxH, qt.textSize().height() + 4);
                    }
                }

                if (maxSigBoxH > 0 && pl->axisEnabled(QwtPlot::yLeft)
                    && !gr->axisBreak(QwtPlot::yLeft).enabled) {
                    const QwtScaleEngine *yEng = pl->axisScaleEngine(QwtPlot::yLeft);
                    const QwtScaleDiv *yDiv = pl->axisScaleDiv(QwtPlot::yLeft);
                    if (yEng && yDiv && !Plot::isLog10ScaleEngine(yEng)
                        && !yEng->testAttribute(QwtScaleEngine::Inverted)) {
                        double maxHorizBrkY = -1e300;
                        for (int lid : lineKeys) {
                            ArrowMarker *am = gr->arrow(lid);
                            if (!am || !am->isVisible() || am->yAxis() != QwtPlot::yLeft)
                                continue;
                            const QwtDoublePoint sC = am->startPointCoord();
                            const QwtDoublePoint eC = am->endPointCoord();
                            if (std::fabs(sC.y() - eC.y())
                                <= 1e-4 * (std::fabs(sC.y()) + std::fabs(eC.y()))) {
                                maxHorizBrkY = qMax(maxHorizBrkY, qMax(sC.y(), eC.y()));
                            }
                        }
                        const QwtScaleMap yMap0 = pl->canvasMap(QwtPlot::yLeft);
                        const double chPx = qMax(40.0, std::fabs(yMap0.pDist()));
                        if (maxHorizBrkY > -1e290) {
                            const double topBrkPy = yMap0.xTransform(maxHorizBrkY);
                            const double reqTopPy = double(maxSigBoxH) + 8.0;
                            if (std::isfinite(topBrkPy) && topBrkPy < reqTopPy) {
                                const double yLo = qMin(yDiv->lowerBound(), yDiv->upperBound());
                                const double yHi = qMax(yDiv->lowerBound(), yDiv->upperBound());
                                const double reqFrac = qBound(0.10, reqTopPy / chPx, 0.38);
                                const double newYHi =
                                        qMax(yHi, (maxHorizBrkY - reqFrac * yLo) / (1.0 - reqFrac));
                                if (newYHi > yHi + 1e-9 * (yHi - yLo)
                                    && !gr->isAxisUserLocked(QwtPlot::yLeft)) {
                                    const QwtValueList mTicks =
                                            yDiv->ticks(QwtScaleDiv::MajorTick);
                                    const double step = (mTicks.size() >= 2)
                                            ? std::fabs(mTicks[1] - mTicks[0])
                                            : 0.0;
                                    gr->setScale(QwtPlot::yLeft, yLo, newYHi, step,
                                                 pl->axisMaxMajor(QwtPlot::yLeft),
                                                 pl->axisMaxMinor(QwtPlot::yLeft), 0, false);
                                    // setScale() already kept the markers in place; only the
                                    // secondary axis changes from here.
                                    const Graph::MarkerAxisState axesBefore =
                                            gr->markerAxisState();
                                    gr->updateSecondaryAxis(QwtPlot::yRight);
                                    gr->updateMarkersBoundingRect(axesBefore);
                                    pl->updateLayout();
                                }
                            }
                        }
                    }
                }

                for (int tid : txtKeys) {
                    Legend *tm = gr->textMarker(tid);
                    if (!tm || tm == gr->legend() || !tm->isVisible())
                        continue;
                    const QString st = tm->text().trimmed();
                    const bool isSig = (st == QLatin1String("*") || st == QLatin1String("**")
                                        || st == QLatin1String("***")
                                        || st == QLatin1String("****")
                                        || st.compare(QLatin1String("ns"), Qt::CaseInsensitive) == 0
                                        || st.startsWith(QLatin1String("p="), Qt::CaseInsensitive)
                                        || st.startsWith(QLatin1String("p "), Qt::CaseInsensitive)
                                        || st.startsWith(QLatin1String("<i>p</i>"),
                                                         Qt::CaseInsensitive));
                    if (!isSig || tm->isAnchored())
                        continue;
                    const QwtScaleMap xMap = pl->canvasMap(tm->xAxis());
                    const QwtScaleMap yMap = pl->canvasMap(tm->yAxis());
                    if (std::fabs(xMap.pDist()) < 10.0 || std::fabs(yMap.pDist()) < 10.0)
                        continue;
                    ArrowMarker *bestBrk = nullptr;
                    double bestDyPx = 1e300;
                    const double tmPy = yMap.xTransform(tm->yValue());
                    for (int lid : lineKeys) {
                        ArrowMarker *am = gr->arrow(lid);
                        if (!am || !am->isVisible())
                            continue;
                        const QwtDoublePoint sC = am->startPointCoord();
                        const QwtDoublePoint eC = am->endPointCoord();
                        if (std::fabs(sC.y() - eC.y())
                            > 1e-4 * (std::fabs(sC.y()) + std::fabs(eC.y())))
                            continue;
                        const double xLo = qMin(sC.x(), eC.x());
                        const double xHi = qMax(sC.x(), eC.x());
                        const double span = xHi - xLo;
                        if (tm->xValue() < xLo - 0.35 * span || tm->xValue() > xHi + 0.35 * span)
                            continue;
                        const double brkPy = yMap.xTransform(sC.y());
                        const double dyPx = std::fabs(brkPy - tmPy);
                        if (dyPx < 48.0 && dyPx < bestDyPx) {
                            bestDyPx = dyPx;
                            bestBrk = am;
                        }
                    }
                    if (bestBrk) {
                        QwtText qt(st);
                        qt.setFont(tm->font());
                        const QSize tsz = qt.textSize();
                        const int boxW = tsz.width() + 8;
                        const int boxH = tsz.height() + 4;
                        const QwtDoublePoint sC = bestBrk->startPointCoord();
                        const QwtDoublePoint eC = bestBrk->endPointCoord();
                        const double midPx =
                                0.5 * (xMap.xTransform(sC.x()) + xMap.xTransform(eC.x()));
                        const double brkPy = yMap.xTransform(sC.y());
                        const double targetTopPy = qMax(2.0, brkPy - double(boxH) - 2.0);
                        tm->setOriginCoord(xMap.invTransform(midPx - 0.5 * double(boxW)),
                                           yMap.invTransform(targetTopPy));
                    }
                }
            }
            clampGraphCalloutMarkersInCanvas(gr);
        }
        if (!isInset && !isLinkedOverlay && gr->isPiePlot()) {
            Plot *pl = gr->plotWidget();
            const QwtPlotCurve *pieCv = gr->curve(0);
            double sumY = 0.0;
            double maxPieY = 1.0;
            if (pieCv) {
                for (int k = 0; k < pieCv->dataSize(); ++k) {
                    const double yk = pieCv->y(k);
                    if (std::isfinite(yk) && yk > 0.0) {
                        sumY += yk;
                        if (yk > maxPieY)
                            maxPieY = yk;
                    }
                }
            }
            gr->setScale(QwtPlot::xBottom, -2.0 * maxPieY, 3.0 * maxPieY, 0.0, 5, 0, 0, false);
            gr->setScale(QwtPlot::yLeft, -1.2 * maxPieY, 3.8 * maxPieY, 0.0, 5, 0, 0, false);
            for (int a = 0; a < QwtPlot::axisCnt; ++a)
                gr->enableAxis(a, false);
            gr->drawAxesBackbones(false);
            gr->drawCanvasFrame(false, 0);
            pl->updateLayout();

            Legend *pieLeg = gr->legend();
            const bool hasVisPieLeg = pieLeg && gr->hasLegend() && gr->isLegendVisible();
            const bool legendShowsPct = hasVisPieLeg
                    && pieLeg->text().contains(QLatin1String("\\p{"))
                    && pieLeg->text().contains(QLatin1Char('%'));
            if (legendShowsPct) {
                static const QRegularExpression kPiePctMarkerRx(
                        QStringLiteral("^\\s*\\d+(?:\\.\\d+)?%\\s*$"));
                const QVector<int> tKeys = gr->textMarkerKeys();
                for (int tid : tKeys) {
                    Legend *tm = gr->textMarker(tid);
                    if (tm && tm != pieLeg && kPiePctMarkerRx.match(tm->text()).hasMatch()) {
                        tm->setText(QString());
                        tm->setVisible(false);
                    }
                }
            }
            if (hasVisPieLeg) {
                const QVariant ancProp = pl->property("_toriLegendAnchor");
                const QRect cr0 = pl->plotLayout()->canvasRect();
                QwtText qtLeg(pieLeg->text());
                qtLeg.setFont(pieLeg->font());
                const int estW = qMax(pieLeg->rect().width(), qtLeg.textSize().width() + 24);
                const bool useTopCenter =
                        (ancProp.isValid() && ancProp.toInt() == int(Graph::LegendTopCenter))
                        || (cr0.width() >= 40 && estW > int(0.34 * double(cr0.width())));
                gr->placeLegendAnchor(useTopCenter ? Graph::LegendTopCenter
                                                   : Graph::LegendTopRight);
                pl->updateLayout();
            }

            const QRect cr = pl->plotLayout()->canvasRect();
            if (pieCv && pieCv->dataSize() > 0 && sumY > 0.0 && cr.width() >= 40
                && cr.height() >= 40 && !legendShowsPct) {
                bool hasAnyPieCallout = false;
                const QVector<int> tKeys = gr->textMarkerKeys();
                for (int tid : tKeys) {
                    Legend *tm = gr->textMarker(tid);
                    if (tm && tm != pieLeg && tm->isVisible()
                        && tm->text().trimmed().endsWith(QLatin1Char('%'))) {
                        hasAnyPieCallout = true;
                        break;
                    }
                }
                if (hasAnyPieCallout) {
                    double pieR = 0.285 * qMin(cr.width(), cr.height());
                    double pCx = 0.5 * double(cr.width());
                    double pCy = 0.5 * double(cr.height());
                    if (hasVisPieLeg && pieLeg) {
                        const QRect lr = pieLeg->rect();
                        const QVariant ancProp = pl->property("_toriLegendAnchor");
                        const bool topBand =
                                (ancProp.isValid()
                                 && ancProp.toInt() == int(Graph::LegendTopCenter))
                                || (double(lr.width()) > 0.34 * double(cr.width()));
                        if (topBand) {
                            const double legBottomFrac = qBound(
                                    0.08, double(qMax(4, lr.top()) + lr.height()) / double(cr.height()),
                                    0.72);
                            const double legBottom = legBottomFrac * double(cr.height());
                            const double pad = 0.028 * double(cr.height());
                            const double availH = qMax(0.20 * double(cr.height()),
                                                       double(cr.height()) - legBottom - 2.0 * pad);
                            pieR = qMax(10.0, qMin(0.255 * double(cr.width()), 0.34 * availH));
                            pCx = 0.5 * double(cr.width());
                            pCy = legBottom + pad + 0.5 * availH;
                        } else {
                            pieR = 0.24 * qMin(cr.width(), cr.height());
                            pCx = 0.36 * double(cr.width());
                            pCy = 0.52 * double(cr.height());
                        }
                    }
                    const double lblR = 1.22 * pieR;
                    constexpr double kPi = 3.14159265358979323846;
                    double ang = 90.0;
                    int sliceOrd = 0;
                    QVector<QRect> placedBoxes;
                    if (hasVisPieLeg && pieLeg && pieLeg->rect().isValid())
                        placedBoxes.append(pieLeg->rect());
                    for (int tid : tKeys) {
                        Legend *tm = gr->textMarker(tid);
                        if (!tm || tm == pieLeg || !tm->isVisible())
                            continue;
                        if (!tm->text().trimmed().endsWith(QLatin1Char('%')))
                            continue;
                        while (sliceOrd < pieCv->dataSize()
                               && !(std::isfinite(pieCv->y(sliceOrd))
                                    && pieCv->y(sliceOrd) > 0.0)) {
                            ++sliceOrd;
                        }
                        if (sliceOrd >= pieCv->dataSize())
                            break;
                        const double pctVal = pieCv->y(sliceOrd) / sumY * 100.0;
                        const double degSpan = pctVal * 3.6;
                        const double aRad = (ang - 0.5 * degSpan) * kPi / 180.0;
                        QwtText qt(tm->text().trimmed());
                        qt.setFont(tm->font());
                        const QSize tsz = qt.textSize();
                        const int bw = tsz.width() + 8;
                        const int bh = tsz.height() + 4;
                        const int ox = qBound(2, qRound(pCx + lblR * std::cos(aRad) - 0.5 * bw),
                                              qMax(2, cr.width() - bw - 2));
                        int oy = qBound(2, qRound(pCy - lblR * std::sin(aRad) - 0.5 * bh),
                                        qMax(2, cr.height() - bh - 2));
                        QRect candBox(ox, oy, bw, bh);
                        bool collides = false;
                        for (const QRect &prev : placedBoxes) {
                            if (candBox.intersects(prev)) {
                                collides = true;
                                break;
                            }
                        }
                        if (collides) {
                            const int dirY = (std::sin(aRad) >= 0.0) ? -1 : 1;
                            for (int step = 1; step <= 4 && collides; ++step) {
                                const int tryY = qBound(2, oy + dirY * step * (bh - 2),
                                                        qMax(2, cr.height() - bh - 2));
                                const QRect tryBox(ox, tryY, bw, bh);
                                bool hitAny = false;
                                for (const QRect &prev : placedBoxes) {
                                    if (tryBox.intersects(prev)) {
                                        hitAny = true;
                                        break;
                                    }
                                }
                                if (!hitAny) {
                                    oy = tryY;
                                    candBox = tryBox;
                                    collides = false;
                                }
                            }
                        }
                        if (collides && pctVal < 6.0) {
                            tm->setText(QString());
                            tm->setVisible(false);
                        } else {
                            tm->setOrigin(QPoint(ox, oy));
                            placedBoxes.append(candBox);
                        }
                        ang -= degSpan;
                        ++sliceOrd;
                    }
                }
            }
        }
        const bool barLegend = barLegends.contains(gr) && gr->isLegendVisible();
        if (barLegend) { // without the room that the legend in its old size was given
            for (int a : { int(QwtPlot::yLeft), int(QwtPlot::xBottom) }) {
                if (!gr->isAxisUserLocked(a))
                    gr->setAutoScaleAxis(a);
            }
        }
        const bool barLegendOutside = barLegend && gr->placeBarLegendOutside(barLegends.value(gr));
        if (barLegend && !barLegendOutside) {
            double score = 0.0;
            gr->placeLegendAnchor(Graph::LegendAutoAvoidData, &score);
            gr->raiseTopForLegend(
                    gr->countRectCurveOverlapSamples(gr->legend()->rect()) > 0 ? 100.0 : score);
        }
        if (!isInset && !isLinkedOverlay && !gr->isPiePlot() && gr->hasLegend()
            && gr->isLegendVisible() && !barLegendOutside) {
            Plot *plLeg = gr->plotWidget();
            plLeg->updateLayout();
            const QRect crLeg = plLeg->plotLayout()->canvasRect();
            Legend *legPtr = gr->legend();
            if (legPtr && !gr->isTernaryPlot()
                && plLeg->property("_outsideRightMargin").toInt() <= 0 && crLeg.width() >= 60) {
                const int maxAllowedW = qMax(40, crLeg.width() - 12);
                const int trailPad =
                        (legPtr->frameStyle() == Legend::None && legPtr->numColumns() <= 1)
                        ? qRound(15.0 * qMax(0.25, plLeg->displayFontScale()))
                        : 0;
                if (legPtr->numColumns() > 1
                    && (legPtr->rect().width() - trailPad) > maxAllowedW)
                    legPtr->setNumColumns(1);
                QFont lf = legPtr->font();
                double curPt = lf.pointSizeF();
                if (curPt <= 0.0 && lf.pointSize() > 0)
                    curPt = double(lf.pointSize());
                const double floorPt = (isSlidePreset && spec.pageWidthMm > 120.0) ? 16.0 : 5.0;
                while ((legPtr->rect().width() - trailPad) > maxAllowedW
                       && curPt > floorPt + 0.05) {
                    curPt = qMax(floorPt, curPt - ((curPt > 14.0) ? 1.0 : 0.5));
                    lf.setPointSizeF(curPt);
                    lf.setHintingPreference(QFont::PreferNoHinting);
                    legPtr->setFont(lf);
                }
            }
            const QVariant ancProp = gr->plotWidget()->property("_toriLegendAnchor");
            if (ancProp.isValid()) {
                gr->placeLegendAnchor(static_cast<Graph::LegendAnchor>(ancProp.toInt()));
            } else if (gr->isTernaryPlot() || gr->isPolarPlot() || gr->isPoleFigurePlot()) {
                gr->placeLegendAnchor(Graph::LegendTopRight);
            } else if (legendWasDefaultTopLeft[i]) {
                // No anchor: a legend away from the default top-left corner was placed by the
                // user (dragged, or positioned through the API) and stays where it is.
                gr->placeLegendAnchor(Graph::LegendAutoAvoidData);
            }
            if (legPtr && !gr->isTernaryPlot()
                && plLeg->property("_outsideRightMargin").toInt() <= 0 && crLeg.width() >= 60) {
                const QRect finalLr = legPtr->rect();
                const int trailPad =
                        (legPtr->frameStyle() == Legend::None && legPtr->numColumns() <= 1)
                        ? qRound(15.0 * qMax(0.25, plLeg->displayFontScale()))
                        : 0;
                const int effW = qMax(16, finalLr.width() - trailPad);
                int newX = finalLr.left();
                int newY = finalLr.top();
                if (finalLr.left() + effW > crLeg.width() - 3)
                    newX = qMax(3, crLeg.width() - effW - 3);
                if (newX < 3)
                    newX = 3;
                if (finalLr.bottom() > crLeg.height() - 3)
                    newY = qMax(3, crLeg.height() - finalLr.height() - 3);
                if (newY < 3)
                    newY = 3;
                if (newX != finalLr.left() || newY != finalLr.top())
                    legPtr->setOrigin(QPoint(newX, newY));
            }

            if (gr->isPolarPlot() && gr->legend() && gr->plotWidget()->canvas()) {
                Plot *pl = gr->plotWidget();
                pl->updateLayout();
                const QwtScaleMap yMap = pl->canvasMap(QwtPlot::yLeft);
                const double cy = yMap.xTransform(0.0);
                const double rMax = gr->polarRadiusMax();
                const double ryOuter = std::fabs(yMap.xTransform(rMax) - cy);
                const double lblH = QFontMetricsF(gr->axisFont(QwtPlot::xBottom)).height();
                const double topOf90Px = cy - (ryOuter + 5.5 + 0.95 * lblH);
                const double legBottomPx = double(gr->legend()->rect().bottom() + 4);
                if (ryOuter > 8.0 && legBottomPx > topOf90Px) {
                    const double curYLo = -1.44 * rMax;
                    const double chPx = double(qMax(60, pl->canvas()->height()));
                    const double reqTopFrac =
                            qBound(0.18, (legBottomPx + 6.5 + lblH) / chPx, 0.58);
                    const double newYHi =
                            qMax(1.64 * rMax, (rMax - reqTopFrac * curYLo) / (1.0 - reqTopFrac));
                    const double halfX = 0.5 * (newYHi - curYLo);
                    // Kept by updatePlot() and saved with the project (<ToriPolarView>).
                    gr->setPolarViewRange(-halfX, halfX, curYLo, newYHi);
                    gr->placeLegendAnchor(Graph::LegendTopRight);
                }
            }
        }
        gr->plotWidget()->updateLayout();
        gr->plotWidget()->replot();
    }
    syncChildOverlayAndInsetGeometries();
    double initialViewZoom = desiredUpperZoom;
    {
        ApplicationWindow *mApp = findMultiLayerApp(this);
        QMdiArea *mdi = mdiArea();
        const bool splitMode = mApp && mApp->modernRibbonBar()
                && mApp->modernRibbonBar()->workspaceLayoutMode()
                        == ModernRibbonBar::LayoutSplitTableGraph;
        const bool viewportReady = isVisible()
                || (mdi && mdi->viewport() && mdi->viewport()->isVisible())
                || splitMode;
        if (viewportReady)
            initialViewZoom = qBound(0.35, std::min(desiredUpperZoom, fitPageZoomFactor()), 1.6);
    }
    if (std::fabs(initialViewZoom - 1.0) > 1e-4) {
        const bool prevInternalZoom = d_internal_zoom_change;
        d_internal_zoom_change = true;
        setPageZoom(initialViewZoom);
        d_internal_zoom_change = prevInternalZoom;
        if (syncPresetLinkedTopTitleSpacing(true))
            syncChildOverlayAndInsetGeometries();
    }
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (!gr || !gr->plotWidget() || d_inset_specs.contains(gr) || gr->linkedParentLayer()
            || gr->isPiePlot() || gr->isTernaryPlot() || !gr->hasLegend()
            || !gr->isLegendVisible())
            continue;
        Plot *plLeg = gr->plotWidget();
        if (plLeg->property("_outsideRightMargin").toInt() > 0)
            continue;
        plLeg->updateLayout();
        const QRect crZ = plLeg->plotLayout()->canvasRect();
        Legend *legPtr = gr->legend();
        if (!legPtr || crZ.width() < 60 || crZ.height() < 40)
            continue;
        const int maxAllowedZW = qMax(40, crZ.width() - 12);
        const int trailPadZ =
                (legPtr->frameStyle() == Legend::None && legPtr->numColumns() <= 1)
                ? qRound(15.0 * qMax(0.25, plLeg->displayFontScale()))
                : 0;
        if (legPtr->numColumns() > 1 && (legPtr->rect().width() - trailPadZ) > maxAllowedZW)
            legPtr->setNumColumns(1);
        QFont lf = legPtr->font();
        double curPt = lf.pointSizeF();
        if (curPt <= 0.0 && lf.pointSize() > 0)
            curPt = double(lf.pointSize());
        const double floorPt = (isSlidePreset && spec.pageWidthMm > 120.0) ? 16.0 : 5.0;
        while ((legPtr->rect().width() - trailPadZ) > maxAllowedZW && curPt > floorPt + 0.05) {
            curPt = qMax(floorPt, curPt - ((curPt > 14.0) ? 1.0 : 0.5));
            lf.setPointSizeF(curPt);
            lf.setHintingPreference(QFont::PreferNoHinting);
            legPtr->setFont(lf);
        }
        const QRect finalLr = legPtr->rect();
        if (finalLr.isValid()) {
            const int effW = qMax(16, finalLr.width() - trailPadZ);
            int newX = finalLr.left();
            int newY = finalLr.top();
            if (finalLr.left() + effW > crZ.width() - 3)
                newX = qMax(3, crZ.width() - effW - 3);
            if (newX < 3)
                newX = 3;
            if (finalLr.bottom() > crZ.height() - 3)
                newY = qMax(3, crZ.height() - finalLr.height() - 3);
            if (newY < 3)
                newY = 3;
            if (newX != finalLr.left() || newY != finalLr.top()) {
                legPtr->setOrigin(QPoint(newX, newY));
                plLeg->replot();
            }
        }
    }
    auto expandPresetLinearYHeadroom = [](Graph *gr, double topFrac, double botFrac) -> bool {
        Plot *plt = gr ? gr->plotWidget() : nullptr;
        if (!gr || !plt || gr->axisBreak(QwtPlot::yLeft).enabled)
            return false;
        // A Y range the user fixed (axis dialog, inspector, axis zoom, API limits) is not
        // widened. isAxisUserLocked() alone would also stop ranges the program set.
        if (gr->isAxisRangeUserFixed(QwtPlot::yLeft))
            return false;
        for (QwtPlotItem *it : plt->itemList()) {
            if (it && it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
                return false;
        }
        const bool yLog = (dynamic_cast<const QwtLog10ScaleEngine *>(
                                   plt->axisScaleEngine(QwtPlot::yLeft))
                           != nullptr);
        const QwtScaleDiv *ysd = plt->axisScaleDiv(QwtPlot::yLeft);
        if (yLog || !ysd || !(ysd->lowerBound() < ysd->upperBound()))
            return false;
        const double yLo = ysd->lowerBound();
        const double yHi = ysd->upperBound();
        const double ySpan = yHi - yLo;
        if (!std::isfinite(ySpan) || ySpan <= 0.0)
            return false;
        if (std::abs(yLo) <= 1e-12 * ySpan)
            botFrac = 0.0;
        const double left = gr->headroomLeft(QwtPlot::yLeft);
        if (left < 0.02)
            return false;
        const double part = qMin(1.0, left / (topFrac + botFrac));
        const double newLo = yLo - part * botFrac * ySpan;
        const double newHi = yHi + part * topFrac * ySpan;
        gr->setScale(QwtPlot::yLeft, newLo, newHi, 0.0,
                     qMax(4, plt->axisMaxMajor(QwtPlot::yLeft)), 1, 0, false);
        gr->syncCustomAndWeibullAxes();
        gr->syncChildLinkedLayers();
        plt->replot();
        plt->updateLayout();
        plt->replot();
        return true;
    };
    // Half of the Y range that frees a band of the height of the box: the room is made in steps no
    // larger than needed. Larger ones left the data in a third of the frame.
    auto headroomFor = [](Graph *gr, const Legend *box) {
        const int h = qMax(40, gr->plotWidget()->canvas()->height());
        const int band = box->rect().height() + qMax(14, gr->majorTickLength() + 4) + 10;
        const double share = qBound(0.05, double(band) / h, 0.45);
        return 0.5 * share / (1.0 - share);
    };
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (!gr || !gr->plotWidget())
            continue;
        gr->plotWidget()->updateLayout();
        gr->syncCustomAndWeibullAxes();
        gr->plotWidget()->replot();
        if (d_inset_specs.contains(gr) || gr->linkedParentLayer())
            continue;
        gr->placeAnchoredLabels(true); // before the legend, which has to avoid them
        const QwtScaleDiv yForLabels = *gr->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
        const QVariant ancPostProp = gr->plotWidget()->property("_toriLegendAnchor");
        // d_texts holds the legend itself: only other text markers count as annotations.
        bool hasOtherTextMarker = false;
        for (int tk : gr->textMarkerKeys()) {
            Legend *tm = gr->textMarker(tk);
            if (tm && tm != gr->legend()) {
                hasOtherTextMarker = true;
                break;
            }
        }
        // Re-place only a legend that follows the auto-avoid anchor or still sits at the
        // default position; one the user moved (anchor cleared) stays put.
        const bool legendIsAutoPlaced = ancPostProp.isValid()
                ? (ancPostProp.toInt() == int(Graph::LegendAutoAvoidData))
                : legendWasDefaultTopLeft[i];
        const bool autoLegendAllowed = !gr->isPiePlot() && !gr->isTernaryPlot()
                && !gr->isPolarPlot() && !gr->isPoleFigurePlot() && gr->hasLegend()
                && gr->isLegendVisible() && gr->legend()
                && gr->plotWidget()->property("_outsideRightMargin").toInt() <= 0
                && (legendWasDefaultTopLeft[i] || isSlidePreset || !gr->lineMarkerKeys().isEmpty()
                    || hasOtherTextMarker)
                && legendIsAutoPlaced;
        auto healLegendOverlap = [&](Legend *legPtr) {
            Plot *plLeg = gr->plotWidget();
            const QRect crZ = plLeg->plotLayout()->canvasRect();
            auto measureLegHits = [&]() -> int {
                plLeg->replot();
                plLeg->updateLayout();
                plLeg->replot();
                return gr->countRectCurveOverlapSamples(legPtr->rect(), 0);
            };
            int legHits = measureLegHits();
            if (legHits > 0) {
                gr->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 6);
                legHits = measureLegHits();
            }
            if (legHits > 0 && gr->curves() >= 2 && legPtr->numColumns() == 1
                && crZ.width() >= 60 && legPtr->rect().width() * 17 < crZ.width() * 14) {
                const int prevCols = legPtr->numColumns();
                legPtr->setNumColumns(2);
                gr->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 6);
                const int twoColHits = measureLegHits();
                if (twoColHits < legHits) {
                    legHits = twoColHits;
                } else {
                    legPtr->setNumColumns(prevCols);
                    gr->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 6);
                    legHits = measureLegHits();
                }
            }
            if (legHits > 0) {
                QFont lf = legPtr->font();
                double curPt = (lf.pointSizeF() > 0.0) ? lf.pointSizeF()
                                                       : double(qMax(6, lf.pointSize()));
                const double floorPt = (isSlidePreset && spec.pageWidthMm > 120.0) ? 16.0 : 5.5;
                while (legHits > 0 && curPt > floorPt + 0.05) {
                    curPt = qMax(floorPt, curPt - (curPt > 14.0 ? 1.0 : 0.5));
                    lf.setPointSizeF(curPt);
                    lf.setHintingPreference(QFont::PreferNoHinting);
                    legPtr->setFont(lf);
                    gr->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 6);
                    legHits = measureLegHits();
                }
            }
            // the smallest range among those with the fewest hits
            int fewestHits = legHits;
            const double yLo = plLeg->axisScaleDiv(QwtPlot::yLeft)->lowerBound();
            double yHi = plLeg->axisScaleDiv(QwtPlot::yLeft)->upperBound();
            for (int lPass = 0; lPass < 4 && legHits > 0
                 && expandPresetLinearYHeadroom(gr, headroomFor(gr, legPtr), 0.0);
                 ++lPass) {
                gr->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 6);
                legHits = measureLegHits();
                if (legHits < fewestHits) {
                    fewestHits = legHits;
                    yHi = plLeg->axisScaleDiv(QwtPlot::yLeft)->upperBound();
                }
            }
            if (yHi < plLeg->axisScaleDiv(QwtPlot::yLeft)->upperBound()) { // more did not help
                gr->setScale(QwtPlot::yLeft, yLo, yHi, 0.0,
                             qMax(4, plLeg->axisMaxMajor(QwtPlot::yLeft)), 1, 0, false);
                gr->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 6);
            }
            plLeg->replot();
        };
        const QVector<int> txtKeysPost = gr->textMarkerKeys();
        const auto isProgramCallout = [&](Legend *mrk) {
            if (!mrk || mrk == gr->legend() || !mrk->isVisible())
                return false;
            const QString t = mrk->text().trimmed();
            if (t.isEmpty() || kPanelLabelMarkerRx.match(t).hasMatch())
                return false;
            // Re-place only callouts the program made (marked when it placed them). The fit /
            // stats text is consulted only for a box whose mark is unknown, i.e. one read from
            // a project written before the mark was saved. A box the user wrote or moved (even
            // one reading "E = 70 ± 2 GPa") is the user's layout and keeps its place, font and
            // the axis range.
            return (mrk->isAutoCallout() && !ExtraPlotTypes::isPoleFigureSummary(gr, mrk))
                    || (mrk->autoCalloutMark() == Legend::AutoCalloutMark::Unknown
                        && isFitCalloutText(t));
        };
        QVector<Legend *> callouts;
        for (int key : txtKeysPost) {
            if (isProgramCallout(gr->textMarker(key)))
                callouts.append(gr->textMarker(key));
        }
        if (autoLegendAllowed) {
            // the callouts find a new place below, so they do not keep the legend out of theirs
            for (Legend *mrk : callouts)
                mrk->setVisible(false);
            healLegendOverlap(gr->legend());
            for (Legend *mrk : callouts)
                mrk->setVisible(true);
        }
        Plot *plC = gr->plotWidget();
        const int y = QwtPlot::yLeft;
        for (Legend *mrk : callouts) {
            // More room does not help a box that has the legend or other boxes in its way: it
            // gets the smallest range among those in which it covers clearly less.
            const QwtScaleDiv yStart = *plC->axisScaleDiv(y);
            const double startStep = gr->axisStep(y);
            const int startMajor = plC->axisMaxMajor(y);
            const int startMinor = plC->axisMaxMinor(y);
            const bool startLocked = gr->isAxisUserLocked(y);
            Legend *leg = autoLegendAllowed ? gr->legend() : nullptr;
            const QFont startFont = leg ? leg->font() : QFont();
            const int startColumns = leg ? leg->numColumns() : 1;
            const QPointF startOrigin = leg ? QPointF(leg->xValue(), leg->yValue()) : QPointF();
            double cScore = GraphStatsAndSurfaceFit::placeCalloutAutoAvoid(gr, mrk, 6);
            int calloutHits = gr->countRectCurveOverlapSamples(mrk->rect(), 3);
            double leastCovered = cScore + calloutHits;
            QwtScaleDiv yBest = yStart;
            for (int hPass = 0; hPass < 6 && (cScore >= 25.0 || calloutHits > 0); ++hPass) {
                const QRect crNow = gr->plotWidget()->plotLayout()->canvasRect();
                // an axis that starts at zero is not extended below it
                const bool below = mrk->rect().center().y() > crNow.center().y()
                        && gr->plotWidget()->axisScaleDiv(QwtPlot::yLeft)->lowerBound() != 0.0;
                const double room = headroomFor(gr, mrk);
                if (!expandPresetLinearYHeadroom(gr, below ? 0.0 : room, below ? room : 0.0))
                    break;
                cScore = GraphStatsAndSurfaceFit::placeCalloutAutoAvoid(gr, mrk, 6);
                calloutHits = gr->countRectCurveOverlapSamples(mrk->rect(), 3);
                if (autoLegendAllowed) {
                    // The legend must not take the room just made for this box.
                    const bool clear = cScore < 25.0 && calloutHits == 0;
                    mrk->setVisible(clear);
                    healLegendOverlap(gr->legend());
                    mrk->setVisible(true);
                    cScore = GraphStatsAndSurfaceFit::placeCalloutAutoAvoid(gr, mrk, 6);
                    calloutHits = gr->countRectCurveOverlapSamples(mrk->rect(), 3);
                }
                if (cScore + calloutHits < 0.9 * leastCovered) {
                    leastCovered = cScore + calloutHits;
                    yBest = *plC->axisScaleDiv(y);
                }
            }
            if (*plC->axisScaleDiv(y) != yBest) {
                const bool toStart = yBest == yStart;
                gr->setScale(y, yBest.lowerBound(), yBest.upperBound(), toStart ? startStep : 0.0,
                             toStart ? startMajor : qMax(4, startMajor),
                             toStart ? startMinor : 1, 0, false);
                if (leg && toStart) {
                    leg->setFont(startFont);
                    leg->setNumColumns(startColumns);
                    leg->setOriginCoord(startOrigin.x(), startOrigin.y());
                } else if (leg) {
                    mrk->setVisible(false);
                    gr->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 6);
                    mrk->setVisible(true);
                }
                GraphStatsAndSurfaceFit::placeCalloutAutoAvoid(gr, mrk, 6);
                if (toStart)
                    gr->setAxisUserLocked(y, startLocked);
            }
            gr->syncCustomAndWeibullAxes();
            gr->syncChildLinkedLayers();
            gr->plotWidget()->replot();
        }
        if (*gr->plotWidget()->axisScaleDiv(QwtPlot::yLeft) != yForLabels
            && gr->placeAnchoredLabels(true)) // the lines and peaks have moved
            gr->plotWidget()->replot();
    }
    d_user_zoomed = false;
    emit modifiedPlot();
    if (!suppressUndo && !beforeSnap.isEmpty())
        pushUndoSnapshot(undoLabel, beforeSnap);
}

// ============================================================================
// User-Customizable Graph Style Presets (JSON Persistence + Manager Dialog)
// ============================================================================

namespace {

void registerStylePresetTranslationsOnce()
{
    static bool s_done = false;
    if (s_done)
        return;
    s_done = true;
    auto reg = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerExtraTranslation(
                QString::fromUtf8(en), QString::fromUtf8(ja));
    };
    reg("Manage Style Presets...", "グラフプリセットの編集・追加...");
    reg("Manage Presets...", "プリセット管理...");
    reg("Presets...", "プリセット...");
    reg("Graph Style Preset Manager", "グラフスタイルプリセット管理");
    reg("Apply Preset: %1", "プリセットを適用: %1");
    // Words that other dialogs use too: only for the list of the presets.
    auto regTag = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerContextTranslation(
                QStringLiteral("StylePresets"), QString::fromUtf8(en), QString::fromUtf8(ja));
    };
    regTag("Built-in", "組み込み");
    regTag("Custom", "ユーザー");
    reg("New", "新規追加");
    reg("From Current Graph", "現在のグラフから作成");
    reg("Duplicate", "複製");
    reg("Delete", "削除");
    reg("Reset Default", "初期値に戻す");
    reg("Import JSON...", "JSON 読込...");
    reg("Export JSON...", "JSON 書出...");
    reg("Preset Name:", "プリセット名:");
    reg("Page Width (mm):", "ページ幅 (mm):");
    reg("Page Height (mm):", "ページ高さ (mm):");
    reg("Lock Aspect Ratio", "縦横比を固定");
    reg("Target DPI:", "出力解像度 (DPI):");
    reg("Margin (px):", "余白 (px):");
    reg("Frame & Ticks:", "枠と目盛り:");
    reg("Box + Inward Ticks (ISIJ)", "四辺枠 + 内向き目盛り (ISIJ)");
    reg("Box + Plain Opposite Axes", "四辺枠 (上・右目盛りなし)");
    reg("Open L + Outward Ticks (Nature)", "L字枠 + 外向き目盛り (Nature)");
    reg("Zero-Crossed Axes", "原点交差軸 (0基準)");
    reg("Axis Line Width (px):", "軸線の太さ (px):");
    reg("Minor Tick Length (px):", "副目盛りの長さ (px):");
    reg("Major Tick Length (px):", "主目盛りの長さ (px):");
    reg("Font Family:", "フォント:");
    reg("Axis Title Size (pt):", "軸タイトルサイズ (pt):");
    reg("Tick Label Size (pt):", "目盛り数字サイズ (pt):");
    reg("Legend Size (pt):", "凡例フォントサイズ (pt):");
    reg("Bold", "太字");
    reg("Min Curve Width (px):", "最小曲線幅 (px):");
    reg("Min Symbol Size (px):", "最小シンボルサイズ (px):");
    reg("Legend Frame:", "凡例枠:");
    reg("None (Transparent)", "なし (透過)");
    reg("Line Box", "実線枠");
    reg("Shadow Box", "影付き枠");
    reg("Format axis units as ISIJ slash (Quantity, sym / unit)",
        "軸単位を ISIJ スラッシュ形式 (量, 記号 / 単位) に整形");
    reg("Use large presentation-slide layout rules",
        "スライド向け大フォント・余白レイアウトを使用");
    reg("Save Changes", "変更を保存");
    reg("Save && Apply to Graph", "保存してグラフに適用");
    reg("Close", "閉じる");
    reg("Saved presets to %1", "プリセットを %1 に保存しました");
    reg("Imported %1 preset(s).", "%1 件のプリセットを読み込みました。");
    reg("New Custom Preset", "カスタムプリセット");
    reg("Copy of %1", "%1 のコピー");
    reg("Cannot delete a built-in preset. Use 'Reset Default' to restore its original settings.",
        "組み込みプリセットは削除できません。元に戻すには「初期値に戻す」を使用してください。");
    reg("Custom Preset:", "プリセット:");
    reg("Apply Selected Preset", "選択したプリセットを適用");
    reg("Curve Width (px):", "曲線の太さ (px):");
    reg("Symbol Size (px):", "シンボルサイズ (px):");
    reg("Defaults for New Graphs", "新規グラフの既定");
    reg("Preset applied to new graphs:", "新規グラフに適用するプリセット:");
    reg("Colors for new curves:", "新しい曲線の色:");
    reg("Origin Classic (black, red, blue, ...)", "Origin クラシック (黒・赤・青…)");
    Graph::registerPaletteTranslations();
    reg("Okabe-Ito (Colorblind Safe)", "岡部・伊藤 (色覚バリアフリー)");
    reg("Matplotlib (tab10)", "Matplotlib 既定色 (tab10)");
    reg("Multi-panel page size:", "複数パネルのページ寸法:");
    reg("Preset size per panel (columns x width)", "パネルごとにプリセット寸法 (列数 × 幅)");
    reg("Journal double column (175 mm wide)", "論文 2 段幅 (幅 175 mm)");
    reg("Shared preset folder (read-only):", "共有プリセットフォルダ (読み取り専用):");
    reg("(none)", "(なし)");
    reg("Browse...", "参照...");
    reg("None (keep plain pixel page)", "なし (ピクセル単位のページのまま)");
    reg("Shared", "共有");
    reg("Apply to Graph", "グラフに適用");
    reg("This preset comes from the shared folder and is read-only. Duplicate it to make a personal copy.",
        "このプリセットは共有フォルダのもので読み取り専用です。複製すると自分用のコピーを作れます。");
    reg("%1 was written by a newer ToriGraph (preset format %2; this version reads format %3). Unknown settings are ignored.",
        "%1 は新しい版の ToriGraph で書かれています (プリセット形式 %2、この版が読めるのは形式 %3 まで)。分からない設定は無視しました。");
    reg("Axis title \"%1\" is wider than the axis at %2 pt (size kept; shorten the title or enlarge the page).",
        "軸タイトル「%1」は %2 pt では軸より長くなります (文字サイズは変えていません。タイトルを短くするか、ページを大きくしてください)。");
    reg("Lab Slide (18 pt on slide, 83.3 mm, paste at 140%)",
        "研究室スライド (スライド上で 18 pt、83.3 mm 角、PowerPoint で 140% に拡大)");
    reg("Journal 2-Column (175x85 mm, 600 DPI)", "論文 2 段幅 (175×85 mm, 600 DPI)");
    reg("ISIJ 1-Column (85x85 mm, 600 DPI)", "ISIJ 1段幅 (85×85 mm, 600 DPI)");
    reg("Presentation Slide (28 pt Arial)", "発表スライド (28 pt Arial)");
    reg("Large Slide (28 pt, 185 mm)", "大判スライド (28 pt, 185 mm)");
    reg("Lab Slide (18 pt, 83.3 mm)", "研究室スライド (18 pt, 83.3 mm)");
    reg("Journal 2-Column (175 mm)", "論文 2 段幅 (175 mm)");
    reg("More / Legacy Presets", "その他 / 旧プリセット");
    reg("Show Zoom Connectors", "ズーム接続線を表示");
    reg("Toggle Zoom Connectors", "ズーム接続線の表示切替");
    reg("Move Inset Layer", "インセットレイヤを移動");
    reg("Failed to render EMF graphics.", "EMF グラフィックスの描画に失敗しました。");
    reg("Could not open file for writing: %1", "書き込み用にファイルを開けませんでした: %1");
    reg("Failed to write complete EMF file.", "EMF ファイルの書き込みに失敗しました。");
    reg("Image size is too large to allocate for export.",
        "画像サイズが大きすぎるためエクスポートできません。");
    reg("Failed to initialize image painter.", "画像ペインターの初期化に失敗しました。");
    reg("Could not copy image to clipboard.", "画像をクリップボードにコピーできませんでした。");
    reg("Failed to write image file: %1", "画像ファイルの書き込みに失敗しました: %1");
    reg("EPS/PostScript export is not supported in Qt5 builds; export as PDF or SVG instead.",
        "Qt5 ビルドでは EPS/PostScript エクスポートは未対応です。PDF または SVG で出力してください。");
    reg("Could not open vector output file for writing: %1",
        "ベクター出力ファイルを開けませんでした: %1");
    reg("Failed to write vector output file: %1",
        "ベクター出力ファイルの書き込みに失敗しました: %1");
    reg("Could not open SVG file for writing: %1", "SVG ファイルを開けませんでした: %1");
    reg("Failed to initialize SVG painter.", "SVG ペインターの初期化に失敗しました。");
    reg("Failed to write SVG file: %1", "SVG ファイルの書き込みに失敗しました: %1");
    reg("Failed to update SVG dimensions in %1", "%1 の SVG 寸法を更新できませんでした");
    reg("SVG export is not supported in this build.",
        "このビルドでは SVG エクスポートに対応していません。");
    reg("PowerPoint Paste Scale (%):", "PowerPoint 貼付倍率 (%):");
    reg("OK", "OK");
    reg("Cancel", "キャンセル");
}

QJsonObject stylePresetToJson(const MultiLayer::GraphStylePresetSpec &s)
{
    QJsonObject o;
    o[QStringLiteral("id")] = s.id;
    o[QStringLiteral("name")] = s.name;
    o[QStringLiteral("built_in")] = s.builtIn;
    o[QStringLiteral("page_width_mm")] = s.pageWidthMm;
    o[QStringLiteral("page_height_mm")] = s.pageHeightMm;
    o[QStringLiteral("keep_aspect_ratio")] = s.keepAspectRatio;
    o[QStringLiteral("target_dpi")] = s.targetDpi;
    o[QStringLiteral("margin_px")] = s.marginPx;
    o[QStringLiteral("frame_preset")] = s.framePreset;
    o[QStringLiteral("axis_line_width")] = s.axisLineWidth;
    o[QStringLiteral("minor_tick_len")] = s.minorTickLen;
    o[QStringLiteral("major_tick_len")] = s.majorTickLen;
    o[QStringLiteral("font_family")] = s.fontFamily;
    o[QStringLiteral("axis_title_pt")] = s.axisTitlePt;
    o[QStringLiteral("tick_label_pt")] = s.tickLabelPt;
    o[QStringLiteral("legend_pt")] = s.legendPt;
    o[QStringLiteral("bold_title")] = s.boldTitle;
    o[QStringLiteral("bold_tick")] = s.boldTick;
    o[QStringLiteral("bold_legend")] = s.boldLegend;
    const double effCw = (s.curveWidthF > 0.0) ? s.curveWidthF : double(s.minCurveWidth);
    o[QStringLiteral("curve_width")] = effCw;
    o[QStringLiteral("symbol_size")] = s.minSymbolSize;
    // legacy keys (read by older ToriGraph builds)
    o[QStringLiteral("min_curve_width")] = qBound(1, qRound(effCw), 20);
    o[QStringLiteral("min_symbol_size")] = s.minSymbolSize;
    o[QStringLiteral("legend_frame")] = s.legendFrame;
    const QColor bgColor = s.pageBackground.isValid() ? s.pageBackground : QColor(Qt::white);
    o[QStringLiteral("page_background")] =
            (bgColor.alpha() < 255) ? bgColor.name(QColor::HexArgb) : bgColor.name();
    o[QStringLiteral("format_isij_unit_slash")] = s.formatIsijUnitSlash;
    o[QStringLiteral("large_slide_layout")] = s.largeSlideLayout;
    if (s.slidePastePercent > 0.0)
        o[QStringLiteral("slide_paste_percent")] = s.slidePastePercent;
    return o;
}

MultiLayer::GraphStylePresetSpec stylePresetFromJson(const QJsonObject &o,
                                                     const MultiLayer::GraphStylePresetSpec &fallback)
{
    MultiLayer::GraphStylePresetSpec s = fallback;
    if (o.contains(QStringLiteral("id")))
        s.id = o.value(QStringLiteral("id")).toString(s.id).trimmed();
    if (o.contains(QStringLiteral("name")))
        s.name = o.value(QStringLiteral("name")).toString(s.name).trimmed();
    if (o.contains(QStringLiteral("page_width_mm")))
        s.pageWidthMm = qBound(20.0, o.value(QStringLiteral("page_width_mm")).toDouble(s.pageWidthMm), 1000.0);
    if (o.contains(QStringLiteral("page_height_mm")))
        s.pageHeightMm = qBound(20.0, o.value(QStringLiteral("page_height_mm")).toDouble(s.pageHeightMm), 1000.0);
    if (o.contains(QStringLiteral("keep_aspect_ratio")))
        s.keepAspectRatio = o.value(QStringLiteral("keep_aspect_ratio")).toBool(s.keepAspectRatio);
    if (o.contains(QStringLiteral("target_dpi")))
        s.targetDpi = qBound(72, o.value(QStringLiteral("target_dpi")).toInt(s.targetDpi), 2400);
    if (o.contains(QStringLiteral("margin_px")))
        s.marginPx = qBound(0, o.value(QStringLiteral("margin_px")).toInt(s.marginPx), 80);
    if (o.contains(QStringLiteral("frame_preset")))
        s.framePreset = qBound(0, o.value(QStringLiteral("frame_preset")).toInt(s.framePreset), 3);
    if (o.contains(QStringLiteral("axis_line_width")))
        s.axisLineWidth = qBound(1, o.value(QStringLiteral("axis_line_width")).toInt(s.axisLineWidth), 10);
    if (o.contains(QStringLiteral("minor_tick_len")))
        s.minorTickLen = qBound(0, o.value(QStringLiteral("minor_tick_len")).toInt(s.minorTickLen), 20);
    if (o.contains(QStringLiteral("major_tick_len")))
        s.majorTickLen = qBound(0, o.value(QStringLiteral("major_tick_len")).toInt(s.majorTickLen), 30);
    if (o.contains(QStringLiteral("font_family"))) {
        const QString ff = o.value(QStringLiteral("font_family")).toString().trimmed();
        if (!ff.isEmpty())
            s.fontFamily = ff;
    }
    if (o.contains(QStringLiteral("axis_title_pt")))
        s.axisTitlePt = qBound(5.0, o.value(QStringLiteral("axis_title_pt")).toDouble(s.axisTitlePt), 72.0);
    if (o.contains(QStringLiteral("tick_label_pt")))
        s.tickLabelPt = qBound(5.0, o.value(QStringLiteral("tick_label_pt")).toDouble(s.tickLabelPt), 72.0);
    if (o.contains(QStringLiteral("legend_pt")))
        s.legendPt = qBound(5.0, o.value(QStringLiteral("legend_pt")).toDouble(s.legendPt), 72.0);
    if (o.contains(QStringLiteral("bold_title")))
        s.boldTitle = o.value(QStringLiteral("bold_title")).toBool(s.boldTitle);
    if (o.contains(QStringLiteral("bold_tick")))
        s.boldTick = o.value(QStringLiteral("bold_tick")).toBool(s.boldTick);
    if (o.contains(QStringLiteral("bold_legend")))
        s.boldLegend = o.value(QStringLiteral("bold_legend")).toBool(s.boldLegend);
    if (o.contains(QStringLiteral("curve_width"))) {
        const double defCw = (s.curveWidthF > 0.0) ? s.curveWidthF : double(s.minCurveWidth);
        const double cw = qBound(0.5, o.value(QStringLiteral("curve_width")).toDouble(defCw), 20.0);
        s.curveWidthF = cw;
        s.minCurveWidth = qBound(1, qRound(cw), 20);
    } else if (o.contains(QStringLiteral("min_curve_width"))) {
        s.minCurveWidth = qBound(1, o.value(QStringLiteral("min_curve_width")).toInt(s.minCurveWidth), 20);
        s.curveWidthF = double(s.minCurveWidth);
    }
    if (o.contains(QStringLiteral("symbol_size")))
        s.minSymbolSize = qBound(0, o.value(QStringLiteral("symbol_size")).toInt(s.minSymbolSize), 100);
    else if (o.contains(QStringLiteral("min_symbol_size")))
        s.minSymbolSize = qBound(0, o.value(QStringLiteral("min_symbol_size")).toInt(s.minSymbolSize), 100);
    if (o.contains(QStringLiteral("legend_frame")))
        s.legendFrame = qBound(0, o.value(QStringLiteral("legend_frame")).toInt(s.legendFrame), 2);
    if (o.contains(QStringLiteral("page_background"))) {
        QColor c(o.value(QStringLiteral("page_background")).toString());
        if (c.isValid())
            s.pageBackground = c;
    }
    if (o.contains(QStringLiteral("format_isij_unit_slash")))
        s.formatIsijUnitSlash = o.value(QStringLiteral("format_isij_unit_slash")).toBool(s.formatIsijUnitSlash);
    if (o.contains(QStringLiteral("large_slide_layout")))
        s.largeSlideLayout = o.value(QStringLiteral("large_slide_layout")).toBool(s.largeSlideLayout);
    if (o.contains(QStringLiteral("slide_paste_percent")))
        s.slidePastePercent = qBound(10.0, o.value(QStringLiteral("slide_paste_percent")).toDouble(s.slidePastePercent), 400.0);
    return s;
}

bool writeStylePresetsToJsonFile(const QString &path,
                                 const QVector<MultiLayer::GraphStylePresetSpec> &entries,
                                 QString *errOut)
{
    QJsonArray arr;
    for (const auto &s : entries)
        arr.append(stylePresetToJson(s));
    QJsonObject root;
    root[QStringLiteral("version")] = MultiLayer::stylePresetFormatVersion();
    root[QStringLiteral("presets")] = arr;
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (errOut)
            *errOut = QObject::tr("Could not write file: %1").arg(path);
        return false;
    }
    const qint64 written = f.write(payload);
    if (written != payload.size() || f.error() != QFile::NoError) {
        f.cancelWriting();
        if (errOut)
            *errOut = QObject::tr("Could not write file: %1").arg(path);
        return false;
    }
    if (!f.flush() || !f.commit()) {
        if (errOut)
            *errOut = QObject::tr("Could not write file: %1").arg(path);
        return false;
    }
    return true;
}

bool writeUserStylePresetsArray(const QVector<MultiLayer::GraphStylePresetSpec> &userEntries,
                                QString *errOut)
{
    const QString path = MultiLayer::userStylePresetsFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (!MultiLayer::keepDamagedPresetsFile(path, errOut))
        return false;
    return writeStylePresetsToJsonFile(path, userEntries, errOut);
}

//! Reads the "version" field of a preset document. Files without one are version 1.
int presetDocumentVersion(const QJsonDocument &doc)
{
    if (!doc.isObject())
        return 1;
    const QJsonValue v = doc.object().value(QStringLiteral("version"));
    return v.isDouble() ? qMax(1, v.toInt(1)) : 1;
}

bool parseStylePresetsFromJsonFile(const QString &path, bool readOnly, bool skipEmptyId,
                                   QVector<MultiLayer::GraphStylePresetSpec> *out,
                                   QString *errOut, QString *warnOut = nullptr)
{
    if (!out)
        return false;
    out->clear();
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        if (errOut)
            *errOut = QObject::tr("Could not open file: %1").arg(path);
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    QJsonArray arr;
    if (doc.isObject() && doc.object().contains(QStringLiteral("presets")))
        arr = doc.object().value(QStringLiteral("presets")).toArray();
    else if (doc.isArray())
        arr = doc.array();
    else if (doc.isObject())
        arr.append(doc.object());
    else {
        if (errOut)
            *errOut = QObject::tr("Invalid JSON preset file.");
        return false;
    }
    const int ver = presetDocumentVersion(doc);
    if (ver > MultiLayer::stylePresetFormatVersion() && warnOut) {
        *warnOut = QObject::tr("%1 was written by a newer ToriGraph (preset format %2; this "
                               "version reads format %3). Unknown settings are ignored.")
                           .arg(QFileInfo(path).fileName())
                           .arg(ver)
                           .arg(MultiLayer::stylePresetFormatVersion());
    }
    for (const QJsonValue &v : arr) {
        if (!v.isObject())
            continue;
        MultiLayer::GraphStylePresetSpec base;
        base.builtIn = false;
        MultiLayer::GraphStylePresetSpec parsed = stylePresetFromJson(v.toObject(), base);
        if (skipEmptyId && parsed.id.isEmpty())
            continue;
        parsed.readOnly = readOnly;
        parsed.sourcePath = readOnly ? path : QString();
        out->append(parsed);
    }
    return true;
}

QVector<MultiLayer::GraphStylePresetSpec> readSharedPresetEntriesFromDir(const QString &folder)
{
    QVector<MultiLayer::GraphStylePresetSpec> out;
    if (folder.trimmed().isEmpty())
        return out;
    QDir dir(folder);
    if (!dir.exists())
        return out;
    const QStringList files =
            dir.entryList(QStringList() << QStringLiteral("*.json"), QDir::Files, QDir::Name);
    for (const QString &fn : files) {
        QVector<MultiLayer::GraphStylePresetSpec> filePresets;
        if (parseStylePresetsFromJsonFile(dir.filePath(fn), true, true, &filePresets, nullptr))
            out += filePresets;
    }
    return out;
}

QVector<MultiLayer::GraphStylePresetSpec> readSharedPresetEntries()
{
    return readSharedPresetEntriesFromDir(MultiLayer::sharedStylePresetsFolder());
}

void appendMergedSharedPresets(QVector<MultiLayer::GraphStylePresetSpec> &result,
                               const QVector<MultiLayer::GraphStylePresetSpec> &sharedEntries)
{
    for (const MultiLayer::GraphStylePresetSpec &se : sharedEntries) {
        bool clash = false;
        for (const MultiLayer::GraphStylePresetSpec &r : result) {
            if (r.id.compare(se.id, Qt::CaseInsensitive) == 0) {
                clash = true;
                break;
            }
        }
        if (clash)
            continue;
        MultiLayer::GraphStylePresetSpec shared = se;
        shared.builtIn = false;
        shared.readOnly = true;
        if (shared.name.trimmed().isEmpty())
            shared.name = shared.id;
        result.append(shared);
    }
}

QVector<MultiLayer::GraphStylePresetSpec> readRawUserPresetEntries()
{
    QVector<MultiLayer::GraphStylePresetSpec> out;
    parseStylePresetsFromJsonFile(MultiLayer::userStylePresetsFilePath(), false, true, &out,
                                  nullptr);
    return out;
}

QString canonicalBuiltInAlias(const QString &raw)
{
    const QString k = raw.trimmed().toLower();
    if (k == QLatin1String("isij") || k == QLatin1String("isij_85mm")
        || k == QLatin1String("isij_journal") || k == QLatin1String("isij85"))
        return QStringLiteral("isij_85mm");
    if (k == QLatin1String("slide") || k == QLatin1String("slide_28pt")
        || k == QLatin1String("large_slide")
        || k == QLatin1String("presentation") || k == QLatin1String("presentation_slide"))
        return QStringLiteral("slide_28pt");
    if (k == QLatin1String("lab_slide") || k == QLatin1String("lab_slide_83mm")
        || k == QLatin1String("slide_140"))
        return QStringLiteral("lab_slide_83mm");
    if (k == QLatin1String("2col") || k == QLatin1String("two_column")
        || k == QLatin1String("journal_2col_175mm") || k == QLatin1String("isij_175mm")
        || k == QLatin1String("175mm"))
        return QStringLiteral("journal_2col_175mm");
    return raw.trimmed();
}

void normalizePresetSpecForPersonalSave(MultiLayer::GraphStylePresetSpec &spec,
                                        const QVector<MultiLayer::GraphStylePresetSpec> &builtIns)
{
    spec.id = canonicalBuiltInAlias(spec.id);
    if (spec.id.isEmpty()) {
        spec.id = QStringLiteral("custom_")
                + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    }
    if (spec.name.trimmed().isEmpty())
        spec.name = spec.id;
    spec.readOnly = false;
    spec.sourcePath.clear();
    spec.builtIn = false;
    for (const MultiLayer::GraphStylePresetSpec &d : builtIns) {
        if (d.id.compare(spec.id, Qt::CaseInsensitive) == 0) {
            spec.id = d.id;
            spec.builtIn = true;
            break;
        }
    }
}

} // namespace

QString MultiLayer::newGraphStylePresetId()
{
    QSettings &s = ApplicationWindow::getSettings();
    const QVariant v = s.value(QStringLiteral("/StylePresets/NewGraphPreset"));
    if (!v.isValid())
        return QStringLiteral("isij_85mm");
    const QString id = v.toString().trimmed();
    if (id.compare(QLatin1String("none"), Qt::CaseInsensitive) == 0)
        return QString();
    return id;
}

void MultiLayer::setNewGraphStylePresetId(const QString &id)
{
    QSettings &s = ApplicationWindow::getSettings();
    const QString v = id.trimmed().isEmpty() ? QStringLiteral("none") : id.trimmed();
    s.setValue(QStringLiteral("/StylePresets/NewGraphPreset"), v);
}

QString MultiLayer::sharedStylePresetsFolder()
{
    QSettings &s = ApplicationWindow::getSettings();
    return s.value(QStringLiteral("/StylePresets/SharedFolder"), QString()).toString().trimmed();
}

void MultiLayer::setSharedStylePresetsFolder(const QString &folder)
{
    QSettings &s = ApplicationWindow::getSettings();
    s.setValue(QStringLiteral("/StylePresets/SharedFolder"), folder.trimmed());
}

MultiLayer::MultiPanelSizing MultiLayer::multiPanelSizing()
{
    QSettings &s = ApplicationWindow::getSettings();
    const int v = s.value(QStringLiteral("/StylePresets/MultiPanelSizing"),
                          int(PanelSizingPerPanel))
                          .toInt();
    return (v == int(PanelSizingTwoColumn175)) ? PanelSizingTwoColumn175 : PanelSizingPerPanel;
}

void MultiLayer::setMultiPanelSizing(MultiPanelSizing mode)
{
    QSettings &s = ApplicationWindow::getSettings();
    s.setValue(QStringLiteral("/StylePresets/MultiPanelSizing"), int(mode));
}

void MultiLayer::requestNewGraphStylePreset(Graph *g)
{
    if (!g)
        return;
    MultiLayer *ml = g->multiLayerParent();
    if (!ml || ml->property("_toriNewGraphPresetDone").toBool()
        || ml->property("_toriNewGraphPresetPending").toBool())
        return;
    if (newGraphStylePresetId().isEmpty())
        return;
    // The preset is a convenience for graphs made by hand. Graphs made by scripts, the Python
    // SDK (RPC), headless/batch runs or OLE automation keep the plain defaults, so their output
    // does not depend on a GUI setting; SDK users pick a preset with apply_style_preset().
    if (ApplicationWindow::isNonInteractiveContext(ml))
        return;
    ml->setProperty("_toriNewGraphPresetPending", true);
    // Applied after the creating function has finished (legend, layout and window geometry are
    // in place by then), exactly as if the user had chosen the preset.
    QPointer<MultiLayer> guard(ml);
    QTimer::singleShot(0, ml, [guard]() {
        if (guard)
            guard->applyPendingNewGraphStylePreset();
    });
}

bool MultiLayer::applyPendingNewGraphStylePreset()
{
    if (!property("_toriNewGraphPresetPending").toBool())
        return false;
    setProperty("_toriNewGraphPresetPending", false);
    setProperty("_toriNewGraphPresetDone", true);
    const QString id = newGraphStylePresetId();
    if (id.isEmpty())
        return false;
    bool anyCartesian = false;
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = qobject_cast<Graph *>(graphsList.at(i));
        if (gr && !gr->isPiePlot() && !gr->isTernaryPlot() && !gr->isPolarPlot()
            && !gr->isPoleFigurePlot())
            anyCartesian = true;
    }
    if (!anyCartesian)
        return false;
    GraphStylePresetSpec spec;
    if (!findStylePreset(id, &spec))
        return false;
    ApplicationWindow *app = findMultiLayerApp(this);
    const bool inOriginMode = (app && app->isOriginProUiStyle()) || d_origin_pro_style;
    const int undoBefore = d_undo_stack ? d_undo_stack->count() : -1;
    // In ToriGraph Ribbon MDI mode, a saved graph window geometry wins over preset auto-fit;
    // in OriginPro mode, newly created graph windows always fit snugly around the graph page.
    const bool keepWindowGeometry = !inOriginMode
            && (property("_tg_has_saved_window_geo").toBool()
                || ApplicationWindow::getSettings()
                           .value(QStringLiteral("/2DPlots/LastGraphWindow/HasGeometry"), false)
                           .toBool())
            && !isMaximized();
    const QRect geoBefore = geometry();
    // Worksheet windows a window rectangle covers (the graph was placed beside the worksheet it
    // was made from).
    auto coveredWorksheets = [this](const QRect &r) {
        int n = 0;
        if (QWidget *area = parentWidget()) {
            for (QObject *o : area->children()) {
                auto *w = qobject_cast<QWidget *>(o);
                if (w && w != this && w->isVisible() && w->inherits("Table")
                    && r.intersects(w->geometry()))
                    ++n;
            }
        }
        return n;
    };
    const int coveredBefore = coveredWorksheets(geoBefore);
    const bool prevUserZoomed = d_user_zoomed;
    applyStylePresetSpec(spec);
    if (prevUserZoomed)
        d_user_zoomed = true;
    // The preset's window fit must not push the graph over its worksheet in Ribbon MDI mode:
    // the window keeps its place and size there, and the page zoom follows the window.
    const bool fitCoversWorksheet = !inOriginMode && !isMaximized() && geometry() != geoBefore
            && coveredWorksheets(geometry()) > coveredBefore;
    if ((keepWindowGeometry || fitCoversWorksheet) && geoBefore.width() >= 100
        && geoBefore.height() >= 100 && geometry() != geoBefore)
        setGeometry(geoBefore);
    // Part of creating the graph, not an edit the user should undo step by step.
    if (d_undo_stack && undoBefore == 0)
        d_undo_stack->clear();
    return true;
}

void MultiLayer::finishNewGraphStylePreset()
{
    if (!property("_toriNewGraphPresetDone").toBool())
        return;
    setProperty("_toriNewGraphPresetPending", true);
    applyPendingNewGraphStylePreset();
}

bool MultiLayer::keepDamagedPresetsFile(const QString &path, QString *errOut)
{
    QFile f(path);
    if (!f.exists())
        return true;
    if (!f.open(QIODevice::ReadOnly)) {
        if (errOut)
            *errOut = QObject::tr("Could not open file: %1").arg(path);
        return false;
    }
    const QByteArray json = f.readAll();
    f.close();
    if (json.trimmed().isEmpty() || !QJsonDocument::fromJson(json).isNull())
        return true;
    QString kept = path + QStringLiteral(".damaged");
    for (int i = 2; QFile::exists(kept); ++i)
        kept = path + QStringLiteral(".damaged%1").arg(i);
    if (QFile::rename(path, kept))
        return true;
    if (errOut)
        *errOut = QObject::tr("Could not write file: %1").arg(kept);
    return false;
}

QString MultiLayer::userStylePresetsFilePath()
{
    // An isolated settings file (tests/automation) must also isolate its companion presets.
    // Otherwise a regression run can overwrite the user's real GUI presets.
    const QByteArray overrideIni = qgetenv("TORIGRAPH_SETTINGS_INI");
    if (!overrideIni.isEmpty()) {
        const QFileInfo settingsFile(QString::fromLocal8Bit(overrideIni));
        return settingsFile.absoluteFilePath() + QStringLiteral(".graph_style_presets.json");
    }
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (base.isEmpty())
        base = QDir::homePath() + QStringLiteral("/.torigraph");
    return QDir(base).filePath(QStringLiteral("graph_style_presets.json"));
}

QVector<MultiLayer::GraphStylePresetSpec> MultiLayer::defaultBuiltInStylePresets()
{
    QVector<GraphStylePresetSpec> defs;
    defs.reserve(4);

    GraphStylePresetSpec isij;
    isij.id = QStringLiteral("isij_85mm");
    isij.name = QStringLiteral("ISIJ 1-Column (85x85 mm, 600 DPI)");
    isij.builtIn = true;
    isij.pageWidthMm = 85.0;
    isij.pageHeightMm = 85.0;
    isij.keepAspectRatio = true;
    isij.targetDpi = 600;
    isij.marginPx = 6;
    isij.framePreset = static_cast<int>(Graph::FrameBoxInwardTicks);
    isij.axisLineWidth = 1;
    isij.minorTickLen = 2;
    isij.majorTickLen = 4;
    isij.fontFamily = QStringLiteral("Arial");
    isij.axisTitlePt = 11.0;
    isij.tickLabelPt = 10.0;
    isij.legendPt = 9.0;
    isij.minCurveWidth = 2;
    isij.minSymbolSize = 7;
    isij.legendFrame = Legend::None;
    isij.pageBackground = Qt::white;
    isij.formatIsijUnitSlash = true;
    isij.largeSlideLayout = false;
    defs.append(isij);

    GraphStylePresetSpec slide;
    slide.id = QStringLiteral("slide_28pt");
    slide.name = QStringLiteral("Large Slide (28 pt, 185 mm)");
    slide.builtIn = true;
    slide.pageWidthMm = 185.0;
    slide.pageHeightMm = 185.0;
    slide.keepAspectRatio = true;
    slide.targetDpi = 300;
    slide.marginPx = 10;
    slide.framePreset = static_cast<int>(Graph::FrameBoxInwardTicks);
    slide.axisLineWidth = 1;
    slide.minorTickLen = 2;
    slide.majorTickLen = 4;
    slide.fontFamily = QStringLiteral("Arial");
    slide.axisTitlePt = 28.0;
    slide.tickLabelPt = 28.0;
    slide.legendPt = 24.0;
    slide.minCurveWidth = 3;
    slide.minSymbolSize = 12;
    slide.legendFrame = Legend::None;
    slide.pageBackground = Qt::white;
    slide.formatIsijUnitSlash = false;
    slide.largeSlideLayout = true;
    defs.append(slide);

    // E3: lab slide preset. The lab pastes slide graphs as an 83.3 mm square page (the size of
    // an 8.2 in Origin page copied at 40 %) and enlarges it to 140 % in PowerPoint (11.7 cm
    // square). ToriGraph pastes at the physical page size, so the text is sized for how it should
    // read on the slide after that enlargement: axis titles and tick labels 18 pt / 1.40 = 12.9 pt
    // (18 pt on the slide), legend 11.5 pt (16 pt on the slide; same 12.9 / 11.2 ratio over the
    // former 10 pt). The former 11.2 pt (= Origin 28 pt x 0.40) only read as 15.7 pt on a slide.
    GraphStylePresetSpec lab;
    lab.id = QStringLiteral("lab_slide_83mm");
    lab.name = QStringLiteral("Lab Slide (18 pt on slide, 83.3 mm, paste at 140%)");
    lab.builtIn = true;
    lab.pageWidthMm = 83.3;
    lab.pageHeightMm = 83.3;
    lab.keepAspectRatio = true;
    lab.targetDpi = 600;
    lab.marginPx = 6;
    lab.framePreset = static_cast<int>(Graph::FrameBoxInwardTicks);
    lab.axisLineWidth = 1;
    lab.minorTickLen = 2;
    lab.majorTickLen = 4;
    lab.fontFamily = QStringLiteral("Arial");
    lab.axisTitlePt = 12.9;
    lab.tickLabelPt = 12.9;
    lab.legendPt = 11.5;
    lab.minCurveWidth = 2;
    lab.minSymbolSize = 7;
    lab.legendFrame = Legend::None;
    lab.pageBackground = Qt::white;
    lab.formatIsijUnitSlash = false;
    lab.largeSlideLayout = false;
    lab.slidePastePercent = 140.0; // E8: "Send to PowerPoint" pastes it at this size
    defs.append(lab);

    // E3: journal double-column width (175 mm).
    GraphStylePresetSpec twoCol;
    twoCol.id = QStringLiteral("journal_2col_175mm");
    twoCol.name = QStringLiteral("Journal 2-Column (175x85 mm, 600 DPI)");
    twoCol.builtIn = true;
    twoCol.pageWidthMm = 175.0;
    twoCol.pageHeightMm = 85.0;
    twoCol.keepAspectRatio = true;
    twoCol.targetDpi = 600;
    twoCol.marginPx = 6;
    twoCol.framePreset = static_cast<int>(Graph::FrameBoxInwardTicks);
    twoCol.axisLineWidth = 1;
    twoCol.minorTickLen = 2;
    twoCol.majorTickLen = 4;
    twoCol.fontFamily = QStringLiteral("Arial");
    twoCol.axisTitlePt = 11.0;
    twoCol.tickLabelPt = 10.0;
    twoCol.legendPt = 9.0;
    twoCol.minCurveWidth = 2;
    twoCol.minSymbolSize = 7;
    twoCol.legendFrame = Legend::None;
    twoCol.pageBackground = Qt::white;
    twoCol.formatIsijUnitSlash = true;
    twoCol.largeSlideLayout = false;
    defs.append(twoCol);

    return defs;
}

QVector<MultiLayer::GraphStylePresetSpec> MultiLayer::listStylePresets()
{
    registerStylePresetTranslationsOnce();
    QVector<GraphStylePresetSpec> result = defaultBuiltInStylePresets();
    const QVector<GraphStylePresetSpec> userEntries = readRawUserPresetEntries();

    for (const GraphStylePresetSpec &ue : userEntries) {
        bool merged = false;
        for (int i = 0; i < result.size(); ++i) {
            if (result[i].id.compare(ue.id, Qt::CaseInsensitive) == 0) {
                GraphStylePresetSpec ov = ue;
                ov.id = result[i].id;
                ov.builtIn = true;
                if (ov.name.trimmed().isEmpty())
                    ov.name = result[i].name;
                if (ov.slidePastePercent <= 0.0)
                    ov.slidePastePercent = result[i].slidePastePercent;
                result[i] = ov;
                merged = true;
                break;
            }
        }
        if (!merged) {
            GraphStylePresetSpec custom = ue;
            custom.builtIn = false;
            if (custom.name.trimmed().isEmpty())
                custom.name = custom.id;
            result.append(custom);
        }
    }
    // E4: presets from the shared (lab) folder are merged read-only. Built-in and personal
    // presets win on an id clash so a shared file can never silently change them.
    appendMergedSharedPresets(result, readSharedPresetEntries());
    return result;
}

bool MultiLayer::findStylePreset(const QString &idOrName, GraphStylePresetSpec *outSpec)
{
    const QString key = canonicalBuiltInAlias(idOrName);
    if (key.isEmpty())
        return false;
    const QVector<GraphStylePresetSpec> all = listStylePresets();
    for (const GraphStylePresetSpec &s : all) {
        if (s.id.compare(key, Qt::CaseInsensitive) == 0) {
            if (outSpec)
                *outSpec = s;
            return true;
        }
    }
    for (const GraphStylePresetSpec &s : all) {
        if (s.name.compare(idOrName.trimmed(), Qt::CaseInsensitive) == 0
            || (s.builtIn
                && QObject::tr(s.name.toUtf8().constData())
                           .compare(idOrName.trimmed(), Qt::CaseInsensitive)
                        == 0)) {
            if (outSpec)
                *outSpec = s;
            return true;
        }
    }
    return false;
}

bool MultiLayer::saveStylePreset(const GraphStylePresetSpec &inSpec, QString *errOut,
                                 GraphStylePresetSpec *saved)
{
    GraphStylePresetSpec spec = inSpec;
    normalizePresetSpecForPersonalSave(spec, defaultBuiltInStylePresets());
    if (saved)
        *saved = spec;

    QVector<GraphStylePresetSpec> userEntries = readRawUserPresetEntries();
    bool replaced = false;
    for (int i = 0; i < userEntries.size(); ++i) {
        if (userEntries[i].id.compare(spec.id, Qt::CaseInsensitive) == 0) {
            userEntries[i] = spec;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        userEntries.append(spec);
    return writeUserStylePresetsArray(userEntries, errOut);
}

bool MultiLayer::deleteStylePreset(const QString &id, QString *errOut)
{
    const QString key = canonicalBuiltInAlias(id);
    for (const GraphStylePresetSpec &d : defaultBuiltInStylePresets()) {
        if (d.id.compare(key, Qt::CaseInsensitive) == 0) {
            if (errOut)
                *errOut = QObject::tr(
                        "Cannot delete a built-in preset. Use 'Reset Default' to restore its original settings.");
            return false;
        }
    }
    QVector<GraphStylePresetSpec> userEntries = readRawUserPresetEntries();
    bool inUserFile = false;
    for (const GraphStylePresetSpec &u : userEntries) {
        if (u.id.compare(key, Qt::CaseInsensitive) == 0)
            inUserFile = true;
    }
    if (!inUserFile) {
        for (const GraphStylePresetSpec &se : readSharedPresetEntries()) {
            if (se.id.compare(key, Qt::CaseInsensitive) == 0) {
                if (errOut)
                    *errOut = QObject::tr("This preset comes from the shared folder and is "
                                          "read-only. Duplicate it to make a personal copy.");
                return false;
            }
        }
    }
    int removed = 0;
    for (int i = userEntries.size() - 1; i >= 0; --i) {
        if (userEntries[i].id.compare(key, Qt::CaseInsensitive) == 0) {
            userEntries.removeAt(i);
            ++removed;
        }
    }
    if (removed == 0)
        return false;
    return writeUserStylePresetsArray(userEntries, errOut);
}

bool MultiLayer::resetBuiltInStylePreset(const QString &id, QString *errOut)
{
    const QString key = canonicalBuiltInAlias(id);
    QVector<GraphStylePresetSpec> userEntries = readRawUserPresetEntries();
    for (int i = userEntries.size() - 1; i >= 0; --i) {
        if (userEntries[i].id.compare(key, Qt::CaseInsensitive) == 0)
            userEntries.removeAt(i);
    }
    return writeUserStylePresetsArray(userEntries, errOut);
}

bool MultiLayer::exportStylePresetsToJson(const QString &filePath, QString *errOut)
{
    return writeStylePresetsToJsonFile(filePath, listStylePresets(), errOut);
}

int MultiLayer::importStylePresetsFromJson(const QString &filePath, QString *errOut)
{
    QVector<GraphStylePresetSpec> parsedSpecs;
    QString warnMsg;
    if (!parseStylePresetsFromJsonFile(filePath, false, false, &parsedSpecs, errOut, &warnMsg))
        return -1;
    if (errOut && !warnMsg.isEmpty())
        *errOut = warnMsg;

    int count = 0;
    for (const GraphStylePresetSpec &parsed : parsedSpecs) {
        QString saveErr;
        if (saveStylePreset(parsed, &saveErr))
            ++count;
        else if (errOut && !saveErr.isEmpty())
            *errOut = saveErr;
    }
    return count;
}

MultiLayer::GraphStylePresetSpec MultiLayer::captureStylePresetSpec(const QString &name) const
{
    GraphStylePresetSpec s;
    s.id = QStringLiteral("custom_")
            + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    s.name = name.trimmed().isEmpty() ? QObject::tr("New Custom Preset") : name.trimmed();
    s.builtIn = false;

    double pageW = d_page_width_val;
    double pageH = d_page_height_val;
    if (d_page_unit == UnitPx && canvas && canvas->width() > 0 && canvas->height() > 0
        && d_page_zoom > 1e-6) {
        pageW = double(canvas->width()) / d_page_zoom;
        pageH = double(canvas->height()) / d_page_zoom;
    }

    constexpr double screenPpi = 96.0;
    auto toMm = [&](double val) -> double {
        switch (d_page_unit) {
        case UnitMm:
            return val;
        case UnitCm:
            return val * 10.0;
        case UnitInch:
            return val * 25.4;
        case UnitPx:
        default:
            return val * 25.4 / screenPpi;
        }
    };
    s.pageWidthMm = qBound(20.0, toMm(pageW), 1000.0);
    s.pageHeightMm = qBound(20.0, toMm(pageH), 1000.0);
    s.keepAspectRatio = d_keep_aspect_ratio;
    s.targetDpi = qBound(72, d_page_dpi, 2400);
    s.marginPx = qBound(0, left_margin, 80);
    s.pageBackground = d_page_bg_color.isValid() ? d_page_bg_color : QColor(Qt::white);

    if (Graph *g = active_graph) {
        const QFont tf = g->axisTitleFont(QwtPlot::xBottom);
        const QFont lf = g->axisFont(QwtPlot::xBottom);
        if (!tf.family().isEmpty())
            s.fontFamily = tf.family();
        s.axisTitlePt = (tf.pointSizeF() > 0.0) ? tf.pointSizeF() : double(qMax(6, tf.pointSize()));
        s.tickLabelPt = (lf.pointSizeF() > 0.0) ? lf.pointSizeF() : double(qMax(6, lf.pointSize()));
        s.boldTitle = tf.bold();
        s.boldTick = lf.bold();
        if (Legend *leg = g->legend()) {
            const QFont legF = leg->font();
            s.legendPt = (legF.pointSizeF() > 0.0) ? legF.pointSizeF()
                                                   : double(qMax(6, legF.pointSize()));
            s.boldLegend = legF.bold();
            s.legendFrame = qBound(0, leg->frameStyle(), 2);
        } else {
            s.legendPt = qMax(6.0, s.tickLabelPt - 1.0);
        }
        if (Plot *pl = g->plotWidget())
            s.axisLineWidth = qBound(1, pl->axesLinewidth(), 10);
        s.minorTickLen = qBound(0, g->minorTickLength(), 20);
        s.majorTickLen = qBound(0, g->majorTickLength(), 30);
        s.largeSlideLayout = (s.axisTitlePt >= 20.0 || s.tickLabelPt >= 20.0);
        s.formatIsijUnitSlash = (g->axisUnitFormat() == Column::UnitFormat::ISIJSlash);
        const bool topOn = g->plotWidget() && g->plotWidget()->axisEnabled(QwtPlot::xTop);
        const bool rightOn = g->plotWidget() && g->plotWidget()->axisEnabled(QwtPlot::yRight);
        // see Graph::applyFramePreset
        Plot *framePlot = g->plotWidget();
        Grid *zeroLines = g->grid();
        auto plainAxis = [framePlot](int axis) {
            return framePlot->getMajorTicksType().value(axis, ScaleDraw::In) == ScaleDraw::None;
        };
        if (framePlot && zeroLines && zeroLines->xZeroLineEnabled() && zeroLines->yZeroLineEnabled()
            && !g->isAxisBackboneVisible(QwtPlot::xBottom)
            && !g->isAxisBackboneVisible(QwtPlot::yLeft))
            s.framePreset = static_cast<int>(Graph::FrameZeroCrossed);
        else if (!topOn || !rightOn)
            s.framePreset = static_cast<int>(Graph::FrameOpenL);
        else if (plainAxis(QwtPlot::xTop) || plainAxis(QwtPlot::yRight))
            s.framePreset = static_cast<int>(Graph::FrameBoxPlainOpposite);
        else
            s.framePreset = static_cast<int>(Graph::FrameBoxInwardTicks);
        for (int cIdx = 0; cIdx < g->curves(); ++cIdx) {
            QwtPlotCurve *c = g->curve(cIdx);
            if (!c || c->rtti() != QwtPlotItem::Rtti_PlotCurve)
                continue;
            const double cw = (c->pen().widthF() > 0.0) ? c->pen().widthF()
                                                        : double(qMax(1, c->pen().width()));
            if (c->pen().style() != Qt::NoPen) {
                s.curveWidthF = qBound(0.5, cw, 20.0);
                s.minCurveWidth = qBound(1, qRound(s.curveWidthF), 20);
            }
            if (c->symbol().style() != QwtSymbol::NoSymbol)
                s.minSymbolSize = qBound(0, c->symbol().size().width(), 100);
            break;
        }
    }
    return s;
}

QStringList MultiLayer::stylePresetChangedElements(const GraphStylePresetSpec &spec)
{
    QStringList out;
    auto ptOf = [](const QFont &f) {
        return (f.pointSizeF() > 0.0) ? f.pointSizeF() : double(qMax(0, f.pointSize()));
    };
    auto differs = [](double a, double b) { return a > 0.0 && qAbs(a - b) > 0.05; };
    auto ptText = [](double from, double to) {
        return QStringLiteral("%1 -> %2 pt")
                .arg(QLocale().toString(from, 'g', 3), QLocale().toString(to, 'g', 3));
    };
    auto item = [](const QString &what, const QString &detail) {
        return what + QStringLiteral(" (") + detail + QLatin1Char(')');
    };
    double wMm = -1.0;
    double hMm = -1.0;
    if (d_page_unit != UnitPx) {
        const double f = (d_page_unit == UnitCm) ? 10.0 : (d_page_unit == UnitInch) ? 25.4 : 1.0;
        wMm = pageWidthPhysical() * f;
        hMm = pageHeightPhysical() * f;
    }
    if (wMm < 0.0 || qAbs(wMm - spec.pageWidthMm) > 0.05 || qAbs(hMm - spec.pageHeightMm) > 0.05)
        out << item(tr("page size"),
                    QStringLiteral("%1 x %2 mm")
                            .arg(QLocale().toString(spec.pageWidthMm, 'g', 4),
                                 QLocale().toString(spec.pageHeightMm, 'g', 4)));
    Graph *gr = activeGraph();
    if (!gr || !gr->plotWidget())
        return out;
    Plot *plot = gr->plotWidget();
    const int ax = QwtPlot::xBottom;
    const QFont titleF = gr->axisTitleFont(ax);
    if (differs(ptOf(titleF), spec.axisTitlePt))
        out << item(tr("axis title"), ptText(ptOf(titleF), spec.axisTitlePt));
    else if (titleF.bold() != spec.boldTitle)
        out << item(tr("axis title"), spec.boldTitle ? tr("bold") : tr("bold removed"));
    const QFont tickF = gr->axisFont(ax);
    if (differs(ptOf(tickF), spec.tickLabelPt))
        out << item(tr("tick numbers"), ptText(ptOf(tickF), spec.tickLabelPt));
    const QwtText pTitle = plot->title();
    if (!pTitle.text().trimmed().isEmpty()) {
        const double tp = ptOf(pTitle.font());
        if (differs(tp, spec.axisTitlePt))
            out << item(tr("graph title"), ptText(tp, spec.axisTitlePt));
        else if (!spec.boldTitle
                 && (pTitle.font().bold() || pTitle.text().contains(QLatin1String("<b>"))))
            out << item(tr("graph title"), tr("bold removed"));
    }
    if (Legend *leg = gr->legend()) {
        const double lp = ptOf(leg->font());
        if (differs(lp, spec.legendPt))
            out << item(tr("legend"), ptText(lp, spec.legendPt));
        if (leg->textColor().rgb() != QColor(Qt::black).rgb())
            out << item(tr("legend"), tr("text color to black"));
    }
    bool annotSize = false;
    bool annotBold = false;
    bool annotColor = false;
    for (int key : gr->textMarkerKeys()) {
        Legend *mrk = gr->textMarker(key);
        if (!mrk || mrk == gr->legend() || mrk->text().contains(QLatin1String("\\c{")))
            continue;
        const double mp = ptOf(mrk->font());
        if (mp > 0.0 && mp <= 12.0 + 1e-6 && differs(mp, spec.legendPt))
            annotSize = true;
        if (mrk->font().bold())
            annotBold = true;
        if (mrk->textColor().lightness() <= 200
            && mrk->textColor().rgb() != QColor(Qt::black).rgb())
            annotColor = true;
    }
    if (annotSize)
        out << item(tr("annotation"), tr("size"));
    if (annotBold)
        out << item(tr("annotation"), tr("bold removed"));
    if (annotColor)
        out << item(tr("annotation"), tr("text color to black"));
    const double targetW =
            (spec.curveWidthF > 0.0) ? spec.curveWidthF : double(spec.minCurveWidth);
    for (int i = 0; i < gr->curves(); ++i) {
        QwtPlotCurve *c = gr->curve(i);
        if (c && differs(c->pen().widthF(), targetW)) {
            out << tr("curve line width");
            break;
        }
    }
    return out;
}

void MultiLayer::showStylePresetManagerDialog(ApplicationWindow *app, MultiLayer *targetGraph)
{
    registerStylePresetTranslationsOnce();
    QPointer<ApplicationWindow> appGuard(app);
    QPointer<MultiLayer> targetGraphGuard(targetGraph);
    if (appGuard && ApplicationWindow::isNonInteractiveContext(appGuard.data()))
        return;

    if (!targetGraphGuard && appGuard)
        targetGraphGuard = qobject_cast<MultiLayer *>(appGuard->d_workspace.activeSubWindow());

    const QString origNewGraphPresetId = newGraphStylePresetId();
    const QString origCurvePalette = Graph::defaultCurvePaletteName();
    const MultiPanelSizing origPanelSizing = multiPanelSizing();
    const QString origSharedFolder = sharedStylePresetsFolder();
    QString pendingNewGraphPresetId = origNewGraphPresetId;
    QString stagedSharedFolder = origSharedFolder;

    SafeWidgetGuard<QDialog> dlgGuard{ QPointer<QDialog>(new QDialog(appGuard.data())) };
    if (!dlgGuard.ptr)
        return;
    QDialog *dlg = dlgGuard.ptr.data();
    dlg->setWindowTitle(QObject::tr("Graph Style Preset Manager"));
    dlg->setMinimumSize(680, 410);

    QVBoxLayout *rootLay = new QVBoxLayout(dlg);
    rootLay->setContentsMargins(8, 8, 8, 8);
    rootLay->setSpacing(6);
    QHBoxLayout *mainSplit = new QHBoxLayout();

    // Left column: Preset list & CRUD buttons
    QVBoxLayout *leftCol = new QVBoxLayout();
    QListWidget *lw = new QListWidget(dlg);
    lw->setMinimumWidth(235);
    leftCol->addWidget(lw, 1);

    QHBoxLayout *addRow = new QHBoxLayout();
    QPushButton *btnNew = new QPushButton(QObject::tr("New"), dlg);
    QPushButton *btnFromGraph = new QPushButton(QObject::tr("From Current Graph"), dlg);
    btnFromGraph->setEnabled(targetGraphGuard != nullptr);
    addRow->addWidget(btnNew);
    addRow->addWidget(btnFromGraph);
    leftCol->addLayout(addRow);

    QHBoxLayout *actRow = new QHBoxLayout();
    QPushButton *btnDup = new QPushButton(QObject::tr("Duplicate"), dlg);
    QPushButton *btnDel = new QPushButton(QObject::tr("Delete"), dlg);
    QPushButton *btnReset = new QPushButton(QObject::tr("Reset Default"), dlg);
    actRow->addWidget(btnDup);
    actRow->addWidget(btnDel);
    actRow->addWidget(btnReset);
    leftCol->addLayout(actRow);

    QHBoxLayout *ioRow = new QHBoxLayout();
    QPushButton *btnImport = new QPushButton(QObject::tr("Import JSON..."), dlg);
    QPushButton *btnExport = new QPushButton(QObject::tr("Export JSON..."), dlg);
    ioRow->addWidget(btnImport);
    ioRow->addWidget(btnExport);
    leftCol->addLayout(ioRow);

    mainSplit->addLayout(leftCol, 0);

    // Right column: Scrollable parameter editor + global defaults so 911x512 screens fit cleanly
    QScrollArea *rightScroll = new QScrollArea(dlg);
    rightScroll->setFocusPolicy(Qt::NoFocus);
    rightScroll->setWidgetResizable(true);
    rightScroll->setFrameShape(QFrame::NoFrame);
    QWidget *rightScrollContent = new QWidget(rightScroll);
    QVBoxLayout *rightColLay = new QVBoxLayout(rightScrollContent);
    rightColLay->setContentsMargins(4, 0, 4, 0);
    rightColLay->setSpacing(8);

    QLabel *lblReadOnlyHint = new QLabel(
            QObject::tr("This preset comes from the shared folder and is read-only. "
                        "Duplicate it to make a personal copy."),
            rightScrollContent);
    lblReadOnlyHint->setWordWrap(true);
    lblReadOnlyHint->setStyleSheet(
            QStringLiteral("QLabel { color: #64748B; font-style: italic; padding: 2px 6px; }"));
    lblReadOnlyHint->hide();
    rightColLay->addWidget(lblReadOnlyHint);

    QWidget *editorPane = new QWidget(rightScrollContent);
    QFormLayout *form = new QFormLayout(editorPane);
    form->setContentsMargins(6, 2, 2, 2);

    QLineEdit *leName = new QLineEdit(editorPane);
    form->addRow(QObject::tr("Preset Name:"), leName);

    QHBoxLayout *sizeRow = new QHBoxLayout();
    QDoubleSpinBox *sbW = new QDoubleSpinBox(editorPane);
    sbW->setRange(20.0, 1000.0);
    sbW->setDecimals(1);
    QDoubleSpinBox *sbH = new QDoubleSpinBox(editorPane);
    sbH->setRange(20.0, 1000.0);
    sbH->setDecimals(1);
    QCheckBox *chkAspect = new QCheckBox(QObject::tr("Lock Aspect Ratio"), editorPane);
    sizeRow->addWidget(sbW);
    sizeRow->addWidget(new QLabel(QStringLiteral("\u00D7"), editorPane));
    sizeRow->addWidget(sbH);
    sizeRow->addWidget(chkAspect);
    form->addRow(QObject::tr("Page Width (mm):"), sizeRow);

    QHBoxLayout *dpiRow = new QHBoxLayout();
    QSpinBox *sbDpi = new QSpinBox(editorPane);
    sbDpi->setRange(72, 2400);
    sbDpi->setSingleStep(50);
    QSpinBox *sbMargin = new QSpinBox(editorPane);
    sbMargin->setRange(0, 80);
    dpiRow->addWidget(sbDpi);
    dpiRow->addWidget(new QLabel(QObject::tr("Margin (px):"), editorPane));
    dpiRow->addWidget(sbMargin);
    form->addRow(QObject::tr("Target DPI:"), dpiRow);

    QComboBox *cbFrame = new QComboBox(editorPane);
    cbFrame->addItem(QObject::tr("Box + Inward Ticks (ISIJ)"),
                     static_cast<int>(Graph::FrameBoxInwardTicks));
    cbFrame->addItem(QObject::tr("Box + Plain Opposite Axes"),
                     static_cast<int>(Graph::FrameBoxPlainOpposite));
    cbFrame->addItem(QObject::tr("Open L + Outward Ticks (Nature)"),
                     static_cast<int>(Graph::FrameOpenL));
    cbFrame->addItem(QObject::tr("Zero-Crossed Axes"),
                     static_cast<int>(Graph::FrameZeroCrossed));
    form->addRow(QObject::tr("Frame && Ticks:"), cbFrame);

    QHBoxLayout *tickRow = new QHBoxLayout();
    QSpinBox *sbAxisLw = new QSpinBox(editorPane);
    sbAxisLw->setRange(1, 10);
    QSpinBox *sbMinTick = new QSpinBox(editorPane);
    sbMinTick->setRange(0, 20);
    QSpinBox *sbMajTick = new QSpinBox(editorPane);
    sbMajTick->setRange(0, 30);
    tickRow->addWidget(sbAxisLw);
    tickRow->addWidget(new QLabel(QObject::tr("Minor Tick Length (px):"), editorPane));
    tickRow->addWidget(sbMinTick);
    tickRow->addWidget(new QLabel(QObject::tr("Major Tick Length (px):"), editorPane));
    tickRow->addWidget(sbMajTick);
    form->addRow(QObject::tr("Axis Line Width (px):"), tickRow);

    QFontComboBox *cbFont = new QFontComboBox(editorPane);
    form->addRow(QObject::tr("Font Family:"), cbFont);

    QHBoxLayout *fTitleRow = new QHBoxLayout();
    QDoubleSpinBox *sbTitlePt = new QDoubleSpinBox(editorPane);
    sbTitlePt->setRange(5.0, 72.0);
    sbTitlePt->setDecimals(1);
    QCheckBox *chkBoldTitle = new QCheckBox(QObject::tr("Bold"), editorPane);
    fTitleRow->addWidget(sbTitlePt);
    fTitleRow->addWidget(chkBoldTitle);
    form->addRow(QObject::tr("Axis Title Size (pt):"), fTitleRow);

    QHBoxLayout *fTickRow = new QHBoxLayout();
    QDoubleSpinBox *sbTickPt = new QDoubleSpinBox(editorPane);
    sbTickPt->setRange(5.0, 72.0);
    sbTickPt->setDecimals(1);
    QCheckBox *chkBoldTick = new QCheckBox(QObject::tr("Bold"), editorPane);
    fTickRow->addWidget(sbTickPt);
    fTickRow->addWidget(chkBoldTick);
    form->addRow(QObject::tr("Tick Label Size (pt):"), fTickRow);

    QHBoxLayout *fLegRow = new QHBoxLayout();
    QDoubleSpinBox *sbLegPt = new QDoubleSpinBox(editorPane);
    sbLegPt->setRange(5.0, 72.0);
    sbLegPt->setDecimals(1);
    QCheckBox *chkBoldLeg = new QCheckBox(QObject::tr("Bold"), editorPane);
    fLegRow->addWidget(sbLegPt);
    fLegRow->addWidget(chkBoldLeg);
    form->addRow(QObject::tr("Legend Size (pt):"), fLegRow);
    // 改善候補 25: プリセットがグラフタイトルと注記にどう効くかを行として見せる。
    QLabel *lblGraphTitleRule = new QLabel(editorPane);
    lblGraphTitleRule->setObjectName(QStringLiteral("PresetGraphTitleRule"));
    lblGraphTitleRule->setWordWrap(true);
    form->addRow(QObject::tr("Graph Title:"), lblGraphTitleRule);
    QLabel *lblAnnotationRule = new QLabel(editorPane);
    lblAnnotationRule->setObjectName(QStringLiteral("PresetAnnotationRule"));
    lblAnnotationRule->setWordWrap(true);
    form->addRow(QObject::tr("Annotations:"), lblAnnotationRule);
    QPointer<QDoubleSpinBox> safeSbTitlePt(sbTitlePt);
    QPointer<QCheckBox> safeChkBoldTitle(chkBoldTitle);
    QPointer<QDoubleSpinBox> safeSbLegPt(sbLegPt);
    QPointer<QCheckBox> safeChkBoldLeg(chkBoldLeg);
    QPointer<QLabel> safeLblGraphTitleRule(lblGraphTitleRule);
    QPointer<QLabel> safeLblAnnotationRule(lblAnnotationRule);
    auto updateRuleLabels = [safeSbTitlePt, safeChkBoldTitle, safeSbLegPt, safeChkBoldLeg,
                             safeLblGraphTitleRule, safeLblAnnotationRule]() {
        if (!safeSbTitlePt || !safeChkBoldTitle || !safeSbLegPt || !safeChkBoldLeg
            || !safeLblGraphTitleRule || !safeLblAnnotationRule) {
            return;
        }
        safeLblGraphTitleRule->setText(
                QObject::tr("Same as the axis title: %1 pt%2")
                        .arg(QLocale().toString(safeSbTitlePt->value(), 'g', 3),
                             safeChkBoldTitle->isChecked() ? QObject::tr(", bold")
                                                           : QObject::tr(", not bold")));
        safeLblAnnotationRule->setText(
                QObject::tr("Notes up to 12 pt use the legend size (%1 pt%2) and black text; "
                            "larger notes keep their size.")
                        .arg(QLocale().toString(safeSbLegPt->value(), 'g', 3),
                             safeChkBoldLeg->isChecked() ? QObject::tr(", bold")
                                                         : QObject::tr(", not bold")));
    };
    QObject::connect(sbTitlePt, QOverload<double>::of(&QDoubleSpinBox::valueChanged), editorPane,
                     [updateRuleLabels](double) { updateRuleLabels(); });
    QObject::connect(sbLegPt, QOverload<double>::of(&QDoubleSpinBox::valueChanged), editorPane,
                     [updateRuleLabels](double) { updateRuleLabels(); });
    QObject::connect(chkBoldTitle, &QCheckBox::toggled, editorPane,
                     [updateRuleLabels](bool) { updateRuleLabels(); });
    QObject::connect(chkBoldLeg, &QCheckBox::toggled, editorPane,
                     [updateRuleLabels](bool) { updateRuleLabels(); });

    QHBoxLayout *curveRow = new QHBoxLayout();
    QDoubleSpinBox *sbCurveW = new QDoubleSpinBox(editorPane);
    sbCurveW->setRange(0.5, 20.0);
    sbCurveW->setDecimals(1);
    sbCurveW->setSingleStep(0.5);
    QSpinBox *sbSymSz = new QSpinBox(editorPane);
    sbSymSz->setRange(0, 100);
    curveRow->addWidget(sbCurveW);
    curveRow->addWidget(new QLabel(QObject::tr("Symbol Size (px):"), editorPane));
    curveRow->addWidget(sbSymSz);
    form->addRow(QObject::tr("Curve Width (px):"), curveRow);

    QComboBox *cbLegFrame = new QComboBox(editorPane);
    cbLegFrame->addItem(QObject::tr("None (Transparent)"), static_cast<int>(Legend::None));
    cbLegFrame->addItem(QObject::tr("Line Box"), static_cast<int>(Legend::Line));
    cbLegFrame->addItem(QObject::tr("Shadow Box"), static_cast<int>(Legend::Shadow));
    form->addRow(QObject::tr("Legend Frame:"), cbLegFrame);

    QDoubleSpinBox *sbPastePct = new QDoubleSpinBox(editorPane);
    sbPastePct->setRange(10.0, 400.0);
    sbPastePct->setDecimals(0);
    sbPastePct->setSingleStep(10.0);
    sbPastePct->setSuffix(QStringLiteral(" %"));
    form->addRow(QObject::tr("PowerPoint Paste Scale (%):"), sbPastePct);

    QCheckBox *chkIsij = new QCheckBox(
            QObject::tr("Format axis units as ISIJ slash (Quantity, sym / unit)"), editorPane);
    QCheckBox *chkSlide = new QCheckBox(
            QObject::tr("Use large presentation-slide layout rules"), editorPane);
    form->addRow(QString(), chkIsij);
    form->addRow(QString(), chkSlide);

    rightColLay->addWidget(editorPane);
    QLabel *lblPresetDiff = new QLabel(rightScrollContent);
    lblPresetDiff->setObjectName(QStringLiteral("PresetChangedElements"));
    lblPresetDiff->setWordWrap(true);
    rightColLay->addWidget(lblPresetDiff);

    // E1/E4/E5/E7: application-wide defaults that belong with the presets (saved on confirm only).
    QGroupBox *defaultsBox = new QGroupBox(QObject::tr("Defaults for New Graphs"), rightScrollContent);
    QFormLayout *defForm = new QFormLayout(defaultsBox);
    QComboBox *cbNewGraphPreset = new QComboBox(defaultsBox);
    QComboBox *cbCurvePalette = new QComboBox(defaultsBox);
    Graph::registerPaletteTranslations();
    cbCurvePalette->addItem(QObject::tr("ToriGraph Standard (black, vermilion, blue, ...)"),
                            Graph::toriGraphStandardPaletteName());
    cbCurvePalette->addItem(QObject::tr("Origin Classic (black, red, blue, ...)"),
                            Graph::originClassicPaletteName());
    cbCurvePalette->addItem(QObject::tr("Okabe-Ito (Colorblind Safe)"),
                            Graph::okabeItoPaletteName());
    cbCurvePalette->addItem(QObject::tr("Matplotlib (tab10)"), Graph::tab10PaletteName());
    {
        // A palette chosen elsewhere (lab defaults ini, Python) is shown as it is instead of
        // silently displaying the first entry.
        int pIdx = cbCurvePalette->findData(origCurvePalette);
        if (pIdx < 0 && !origCurvePalette.isEmpty()) {
            cbCurvePalette->addItem(QObject::tr(origCurvePalette.toUtf8().constData()),
                                    origCurvePalette);
            pIdx = cbCurvePalette->count() - 1;
        }
        cbCurvePalette->setCurrentIndex(pIdx >= 0 ? pIdx : 0);
    }
    QComboBox *cbPanelSizing = new QComboBox(defaultsBox);
    cbPanelSizing->addItem(QObject::tr("Preset size per panel (columns x width)"),
                           int(PanelSizingPerPanel));
    cbPanelSizing->addItem(QObject::tr("Journal double column (175 mm wide)"),
                           int(PanelSizingTwoColumn175));
    cbPanelSizing->setCurrentIndex(origPanelSizing == PanelSizingTwoColumn175 ? 1 : 0);
    QHBoxLayout *sharedRow = new QHBoxLayout();
    QLineEdit *leShared = new QLineEdit(origSharedFolder, defaultsBox);
    leShared->setPlaceholderText(QObject::tr("(none)"));
    QPushButton *btnSharedBrowse = new QPushButton(QObject::tr("Browse..."), defaultsBox);
    sharedRow->addWidget(leShared, 1);
    sharedRow->addWidget(btnSharedBrowse);
    defForm->addRow(QObject::tr("Preset applied to new graphs:"), cbNewGraphPreset);
    defForm->addRow(QObject::tr("Colors for new curves:"), cbCurvePalette);
    defForm->addRow(QObject::tr("Multi-panel page size:"), cbPanelSizing);
    defForm->addRow(QObject::tr("Shared preset folder (read-only):"), sharedRow);
    rightColLay->addWidget(defaultsBox);
    rightColLay->addStretch(1);

    rightScroll->setWidget(rightScrollContent);
    mainSplit->addWidget(rightScroll, 1);
    rootLay->addLayout(mainSplit, 1);

    // Bottom action buttons (no default/autoDefault so Enter inPreset Name never applies & closes)
    QHBoxLayout *btnRow = new QHBoxLayout();
    QPushButton *btnSave = new QPushButton(QObject::tr("Save Changes"), dlg);
    QPushButton *btnApply = new QPushButton(QObject::tr("Save && Apply to Graph"), dlg);
    btnApply->setEnabled(targetGraphGuard != nullptr);
    QPointer<QPushButton> safeBtnFromGraph(btnFromGraph);
    QPointer<QPushButton> safeBtnApply(btnApply);
    if (targetGraphGuard) {
        QObject::connect(targetGraphGuard.data(), &QObject::destroyed, dlg,
                         [safeBtnFromGraph, safeBtnApply]() {
                             if (safeBtnFromGraph)
                                 safeBtnFromGraph->setEnabled(false);
                             if (safeBtnApply)
                                 safeBtnApply->setEnabled(false);
                         });
    }
    QPushButton *btnOk = new QPushButton(QObject::tr("OK"), dlg);
    QPushButton *btnCancel = new QPushButton(QObject::tr("Cancel"), dlg);
    for (QPushButton *b : { btnNew, btnFromGraph, btnDup, btnDel, btnReset, btnImport, btnExport,
                            btnSharedBrowse, btnSave, btnApply, btnOk, btnCancel }) {
        b->setAutoDefault(false);
        b->setDefault(false);
    }
    btnRow->addStretch(1);
    btnRow->addWidget(btnSave);
    btnRow->addWidget(btnApply);
    btnRow->addWidget(btnOk);
    btnRow->addWidget(btnCancel);
    rootLay->addLayout(btnRow);

    QPointer<QListWidget> safeLw(lw);
    QPointer<QLineEdit> safeLeName(leName);
    QPointer<QLineEdit> safeLeShared(leShared);
    QPointer<QComboBox> safeCbNewGraphPreset(cbNewGraphPreset);
    QPointer<QComboBox> safeCbCurvePalette(cbCurvePalette);
    QPointer<QComboBox> safeCbPanelSizing(cbPanelSizing);

    QVector<GraphStylePresetSpec> presets = listStylePresets();
    int currentEditRow = -1;
    bool loadingUi = false;

    auto displayPresetName = [](const GraphStylePresetSpec &s) -> QString {
        return s.builtIn ? QObject::tr(s.name.toUtf8().constData()) : s.name;
    };

    auto presetListLabel = [&](const GraphStylePresetSpec &s) -> QString {
        const QString tag = s.builtIn
                ? QCoreApplication::translate("StylePresets", "Built-in")
                : (s.readOnly ? QObject::tr("Shared")
                              : QCoreApplication::translate("StylePresets", "Custom"));
        return QStringLiteral("[%1]  %2").arg(tag, displayPresetName(s));
    };

    auto readFormIntoSpec = [&](GraphStylePresetSpec &s) {
        if (!dlgGuard.ptr)
            return;
        const QString enteredName = leName->text().trimmed();
        if (enteredName.isEmpty())
            s.name = s.id;
        else if (!(s.builtIn && enteredName == displayPresetName(s)))
            s.name = enteredName;
        s.pageWidthMm = sbW->value();
        s.pageHeightMm = sbH->value();
        s.keepAspectRatio = chkAspect->isChecked();
        s.targetDpi = sbDpi->value();
        s.marginPx = sbMargin->value();
        s.framePreset = cbFrame->currentData().toInt();
        s.axisLineWidth = sbAxisLw->value();
        s.minorTickLen = sbMinTick->value();
        s.majorTickLen = sbMajTick->value();
        s.fontFamily = cbFont->currentFont().family();
        s.axisTitlePt = sbTitlePt->value();
        s.tickLabelPt = sbTickPt->value();
        s.legendPt = sbLegPt->value();
        s.boldTitle = chkBoldTitle->isChecked();
        s.boldTick = chkBoldTick->isChecked();
        s.boldLegend = chkBoldLeg->isChecked();
        s.curveWidthF = sbCurveW->value();
        s.minCurveWidth = qBound(1, qRound(s.curveWidthF), 20);
        s.minSymbolSize = sbSymSz->value();
        s.legendFrame = cbLegFrame->currentData().toInt();
        const double pct = sbPastePct->value();
        s.slidePastePercent =
                (std::fabs(pct - 100.0) < 1e-6 && s.slidePastePercent <= 0.0) ? 0.0 : pct;
        s.formatIsijUnitSlash = chkIsij->isChecked();
        s.largeSlideLayout = chkSlide->isChecked();
    };

    auto flushCurrentRowToModel = [&]() {
        if (!dlgGuard.ptr || !safeLw || !safeCbNewGraphPreset)
            return;
        if (loadingUi || currentEditRow < 0 || currentEditRow >= presets.size())
            return;
        if (presets[currentEditRow].readOnly)
            return;
        readFormIntoSpec(presets[currentEditRow]);
        if (QListWidgetItem *item = safeLw->item(currentEditRow))
            item->setText(presetListLabel(presets[currentEditRow]));
        const int comboIdx = safeCbNewGraphPreset->findData(presets[currentEditRow].id);
        if (comboIdx >= 0) {
            safeCbNewGraphPreset->setItemText(comboIdx,
                                              displayPresetName(presets[currentEditRow]));
        }
    };

    auto populateForm = [&](int row) {
        if (!dlgGuard.ptr)
            return;
        loadingUi = true;
        if (row < 0 || row >= presets.size()) {
            lblReadOnlyHint->hide();
            editorPane->setEnabled(false);
            btnDup->setEnabled(false);
            btnDel->setEnabled(false);
            btnReset->setEnabled(false);
            if (safeBtnApply)
                safeBtnApply->setEnabled(false);
            loadingUi = false;
            return;
        }
        const GraphStylePresetSpec &s = presets[row];
        leName->setText(displayPresetName(s));
        sbW->setValue(s.pageWidthMm);
        sbH->setValue(s.pageHeightMm);
        chkAspect->setChecked(s.keepAspectRatio);
        sbDpi->setValue(s.targetDpi);
        sbMargin->setValue(s.marginPx);
        const int fIdx = cbFrame->findData(s.framePreset);
        cbFrame->setCurrentIndex(fIdx >= 0 ? fIdx : 0);
        sbAxisLw->setValue(s.axisLineWidth);
        sbMinTick->setValue(s.minorTickLen);
        sbMajTick->setValue(s.majorTickLen);
        cbFont->setCurrentFont(QFont(s.fontFamily));
        sbTitlePt->setValue(s.axisTitlePt);
        sbTickPt->setValue(s.tickLabelPt);
        sbLegPt->setValue(s.legendPt);
        chkBoldTitle->setChecked(s.boldTitle);
        chkBoldTick->setChecked(s.boldTick);
        chkBoldLeg->setChecked(s.boldLegend);
        sbCurveW->setValue((s.curveWidthF > 0.0) ? s.curveWidthF : double(s.minCurveWidth));
        sbSymSz->setValue(s.minSymbolSize);
        const int lIdx = cbLegFrame->findData(s.legendFrame);
        cbLegFrame->setCurrentIndex(lIdx >= 0 ? lIdx : 0);
        sbPastePct->setValue((s.slidePastePercent > 0.0) ? s.slidePastePercent : 100.0);
        chkIsij->setChecked(s.formatIsijUnitSlash);
        chkSlide->setChecked(s.largeSlideLayout);
        updateRuleLabels();
        if (targetGraphGuard) {
            const QStringList diff = targetGraphGuard->stylePresetChangedElements(s);
            lblPresetDiff->setText(diff.isEmpty()
                                           ? QObject::tr("Applying this preset changes nothing "
                                                         "on the active graph.")
                                           : QObject::tr("Applying this preset changes: %1")
                                                     .arg(diff.join(QObject::tr(", "))));
            lblPresetDiff->setVisible(true);
        } else {
            lblPresetDiff->setVisible(false);
        }
        lblReadOnlyHint->setVisible(s.readOnly);
        editorPane->setEnabled(!s.readOnly);
        btnDup->setEnabled(true);
        btnDel->setEnabled(!s.builtIn && !s.readOnly);
        btnReset->setEnabled(s.builtIn);
        btnSave->setEnabled(true);
        if (safeBtnApply) {
            safeBtnApply->setEnabled(targetGraphGuard != nullptr);
            safeBtnApply->setText(s.readOnly ? QObject::tr("Apply to Graph")
                                             : QObject::tr("Save && Apply to Graph"));
        }
        loadingUi = false;
    };

    auto refillNewGraphPresetCombo = [&]() {
        if (!dlgGuard.ptr || !safeCbNewGraphPreset)
            return;
        QSignalBlocker blk(safeCbNewGraphPreset.data());
        safeCbNewGraphPreset->clear();
        safeCbNewGraphPreset->addItem(QObject::tr("None (keep plain pixel page)"), QString());
        for (const GraphStylePresetSpec &s : presets)
            safeCbNewGraphPreset->addItem(displayPresetName(s), s.id);
        const int idx = safeCbNewGraphPreset->findData(pendingNewGraphPresetId);
        safeCbNewGraphPreset->setCurrentIndex(idx >= 0 ? idx : 0);
    };

    auto refreshListUi = [&](const QString &selectId) {
        if (!dlgGuard.ptr || !safeLw)
            return;
        loadingUi = true;
        currentEditRow = -1;
        safeLw->clear();
        int targetRow = 0;
        for (int i = 0; i < presets.size(); ++i) {
            const GraphStylePresetSpec &s = presets[i];
            QListWidgetItem *it = new QListWidgetItem(presetListLabel(s), safeLw.data());
            it->setData(Qt::UserRole, s.id);
            if (!selectId.isEmpty() && s.id.compare(selectId, Qt::CaseInsensitive) == 0)
                targetRow = i;
        }
        if (safeLw->count() > 0) {
            targetRow = qBound(0, targetRow, safeLw->count() - 1);
            safeLw->setCurrentRow(targetRow);
            currentEditRow = targetRow;
        }
        populateForm(currentEditRow);
        refillNewGraphPresetCombo();
    };
    refreshListUi(QString());

    auto insertPersonalPresetInModel = [&](const GraphStylePresetSpec &spec) {
        int insertPos = presets.size();
        for (int i = 0; i < presets.size(); ++i) {
            if (presets[i].readOnly) {
                insertPos = i;
                break;
            }
        }
        presets.insert(insertPos, spec);
    };

    auto reloadSharedIntoStaged = [&](const QString &newFolder) {
        if (!dlgGuard.ptr)
            return;
        flushCurrentRowToModel();
        const QString curId = (currentEditRow >= 0 && currentEditRow < presets.size())
                ? presets[currentEditRow].id
                : QString();
        stagedSharedFolder = newFolder.trimmed();
        for (int i = presets.size() - 1; i >= 0; --i) {
            if (presets[i].readOnly)
                presets.removeAt(i);
        }
        appendMergedSharedPresets(presets, readSharedPresetEntriesFromDir(stagedSharedFolder));
        refreshListUi(curId);
    };

    QObject::connect(cbNewGraphPreset, QOverload<int>::of(&QComboBox::currentIndexChanged), dlg,
                     [&](int) {
                         if (!dlgGuard.ptr || !safeCbNewGraphPreset)
                             return;
                         pendingNewGraphPresetId = safeCbNewGraphPreset->currentData().toString();
                     });
    QObject::connect(leShared, &QLineEdit::editingFinished, dlg, [&]() {
        if (!dlgGuard.ptr || !safeLeShared)
            return;
        const QString next = safeLeShared->text().trimmed();
        if (next == stagedSharedFolder)
            return;
        reloadSharedIntoStaged(next);
    });
    QObject::connect(btnSharedBrowse, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr || !safeLeShared)
            return;
        const QString dir = SafeModal::getExistingDirectory(
                dlgGuard.ptr.data(), QObject::tr("Shared preset folder (read-only):"),
                safeLeShared->text().trimmed().isEmpty() ? QDir::homePath() : safeLeShared->text());
        if (!dlgGuard.ptr || !safeLeShared || dir.isEmpty())
            return;
        safeLeShared->setText(QDir::toNativeSeparators(dir));
        reloadSharedIntoStaged(safeLeShared->text());
    });

    QObject::connect(lw, &QListWidget::currentRowChanged, dlg, [&](int row) {
        if (!dlgGuard.ptr || loadingUi)
            return;
        if (currentEditRow >= 0 && currentEditRow < presets.size() && currentEditRow != row)
            flushCurrentRowToModel();
        currentEditRow = row;
        populateForm(row);
    });

    auto commitAllChanges = [&]() -> bool {
        if (!dlgGuard.ptr || !safeLeShared || !safeCbNewGraphPreset || !safeCbCurvePalette
            || !safeCbPanelSizing) {
            return false;
        }
        if (safeLeShared->text().trimmed() != stagedSharedFolder)
            reloadSharedIntoStaged(safeLeShared->text());
        else
            flushCurrentRowToModel();

        const QVector<GraphStylePresetSpec> builtInDefs = defaultBuiltInStylePresets();
        QVector<GraphStylePresetSpec> userEntriesToWrite;
        for (const GraphStylePresetSpec &s : presets) {
            if (s.readOnly)
                continue;
            if (s.builtIn) {
                bool matchesDefault = false;
                for (const GraphStylePresetSpec &def : builtInDefs) {
                    if (def.id.compare(s.id, Qt::CaseInsensitive) == 0) {
                        matchesDefault = (stylePresetToJson(s) == stylePresetToJson(def));
                        break;
                    }
                }
                if (matchesDefault)
                    continue;
            }
            userEntriesToWrite.append(s);
        }
        QString err;
        if (!writeUserStylePresetsArray(userEntriesToWrite, &err)) {
            if (dlgGuard.ptr)
                SafeModal::warning(dlgGuard.ptr.data(), dlgGuard.ptr->windowTitle(), err);
            return false;
        }
        if (!dlgGuard.ptr || !safeCbNewGraphPreset || !safeCbCurvePalette || !safeCbPanelSizing)
            return false;
        setNewGraphStylePresetId(safeCbNewGraphPreset->currentData().toString());
        Graph::setDefaultCurvePaletteName(safeCbCurvePalette->currentData().toString());
        if (appGuard && appGuard->graphInspectorDock())
            appGuard->graphInspectorDock()->syncSeriesSchemeToDefaultPalette();
        setMultiPanelSizing(static_cast<MultiPanelSizing>(safeCbPanelSizing->currentData().toInt()));
        setSharedStylePresetsFolder(stagedSharedFolder);
        return true;
    };

    QObject::connect(btnNew, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr)
            return;
        flushCurrentRowToModel();
        GraphStylePresetSpec s;
        s.id = QStringLiteral("custom_")
                + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        s.name = QObject::tr("New Custom Preset");
        s.builtIn = false;
        insertPersonalPresetInModel(s);
        refreshListUi(s.id);
        if (safeLeName) {
            safeLeName->setFocus();
            safeLeName->selectAll();
        }
    });

    QObject::connect(btnFromGraph, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr)
            return;
        if (!targetGraphGuard) {
            if (safeBtnFromGraph)
                safeBtnFromGraph->setEnabled(false);
            if (safeBtnApply)
                safeBtnApply->setEnabled(false);
            return;
        }
        flushCurrentRowToModel();
        GraphStylePresetSpec s =
                targetGraphGuard->captureStylePresetSpec(QObject::tr("New Custom Preset"));
        insertPersonalPresetInModel(s);
        refreshListUi(s.id);
        if (safeLeName) {
            safeLeName->setFocus();
            safeLeName->selectAll();
        }
    });

    QObject::connect(btnDup, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr || !safeLw)
            return;
        const int row = safeLw->currentRow();
        if (row < 0 || row >= presets.size())
            return;
        flushCurrentRowToModel();
        GraphStylePresetSpec s = presets[row];
        s.id = QStringLiteral("custom_")
                + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        s.builtIn = false;
        s.readOnly = false;
        s.sourcePath.clear();
        s.name = QObject::tr("Copy of %1").arg(displayPresetName(presets[row]));
        insertPersonalPresetInModel(s);
        refreshListUi(s.id);
    });

    QObject::connect(btnDel, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr || !safeLw)
            return;
        const int row = safeLw->currentRow();
        if (row < 0 || row >= presets.size())
            return;
        flushCurrentRowToModel();
        const GraphStylePresetSpec &target = presets[row];
        if (target.builtIn) {
            SafeModal::information(
                    dlgGuard.ptr.data(), dlgGuard.ptr->windowTitle(),
                    QObject::tr("Cannot delete a built-in preset. Use 'Reset Default' to "
                                "restore its original settings."));
            return;
        }
        if (target.readOnly) {
            SafeModal::information(
                    dlgGuard.ptr.data(), dlgGuard.ptr->windowTitle(),
                    QObject::tr("This preset comes from the shared folder and is read-only. "
                                "Duplicate it to make a personal copy."));
            return;
        }
        if (pendingNewGraphPresetId.compare(target.id, Qt::CaseInsensitive) == 0)
            pendingNewGraphPresetId.clear();
        presets.removeAt(row);
        const QString nextId =
                (!presets.isEmpty()) ? presets[qMin(row, presets.size() - 1)].id : QString();
        refreshListUi(nextId);
    });

    QObject::connect(btnReset, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr || !safeLw)
            return;
        const int row = safeLw->currentRow();
        if (row < 0 || row >= presets.size() || !presets[row].builtIn)
            return;
        const QString id = presets[row].id;
        for (const GraphStylePresetSpec &def : defaultBuiltInStylePresets()) {
            if (def.id.compare(id, Qt::CaseInsensitive) == 0) {
                presets[row] = def;
                refreshListUi(id);
                break;
            }
        }
    });

    QObject::connect(btnExport, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr)
            return;
        flushCurrentRowToModel();
        const QString dlgTitle = dlgGuard.ptr->windowTitle();
        const QString path = SafeModal::getSaveFileName(
                dlgGuard.ptr.data(), QObject::tr("Export JSON..."),
                QDir::homePath() + QStringLiteral("/torigraph_presets.json"),
                QStringLiteral("JSON (*.json)"));
        if (!dlgGuard.ptr || path.isEmpty())
            return;
        QString err;
        if (!writeStylePresetsToJsonFile(path, presets, &err)) {
            SafeModal::warning(dlgGuard.ptr.data(), dlgTitle, err);
        } else {
            SafeModal::information(dlgGuard.ptr.data(), dlgTitle,
                                   QObject::tr("Saved presets to %1").arg(path));
        }
    });

    QObject::connect(btnImport, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr)
            return;
        flushCurrentRowToModel();
        const QString dlgTitle = dlgGuard.ptr->windowTitle();
        const QString path = SafeModal::getOpenFileName(
                dlgGuard.ptr.data(), QObject::tr("Import JSON..."), QDir::homePath(),
                QStringLiteral("JSON (*.json)"));
        if (!dlgGuard.ptr || path.isEmpty())
            return;
        QVector<GraphStylePresetSpec> parsedSpecs;
        QString err;
        QString warnMsg;
        if (!parseStylePresetsFromJsonFile(path, false, false, &parsedSpecs, &err, &warnMsg)) {
            SafeModal::warning(dlgGuard.ptr.data(), dlgTitle, err);
            return;
        }
        const QVector<GraphStylePresetSpec> builtInDefs = defaultBuiltInStylePresets();
        int count = 0;
        QString lastId;
        for (GraphStylePresetSpec spec : parsedSpecs) {
            normalizePresetSpecForPersonalSave(spec, builtInDefs);
            for (int i = presets.size() - 1; i >= 0; --i) {
                if (presets[i].readOnly
                    && presets[i].id.compare(spec.id, Qt::CaseInsensitive) == 0) {
                    presets.removeAt(i);
                }
            }
            bool replaced = false;
            for (int i = 0; i < presets.size(); ++i) {
                if (!presets[i].readOnly
                    && presets[i].id.compare(spec.id, Qt::CaseInsensitive) == 0) {
                    presets[i] = spec;
                    replaced = true;
                    break;
                }
            }
            if (!replaced)
                insertPersonalPresetInModel(spec);
            lastId = spec.id;
            ++count;
        }
        refreshListUi(lastId);
        QString msg = QObject::tr("Imported %1 preset(s).").arg(count);
        if (!warnMsg.isEmpty())
            msg += QStringLiteral("\n\n") + warnMsg;
        if (dlgGuard.ptr)
            SafeModal::information(dlgGuard.ptr.data(), dlgTitle, msg);
    });

    QObject::connect(btnSave, &QPushButton::clicked, dlg, [&]() { commitAllChanges(); });
    QObject::connect(btnApply, &QPushButton::clicked, dlg, [&]() {
        if (!dlgGuard.ptr)
            return;
        if (!targetGraphGuard) {
            if (safeBtnFromGraph)
                safeBtnFromGraph->setEnabled(false);
            if (safeBtnApply)
                safeBtnApply->setEnabled(false);
            return;
        }
        if (!commitAllChanges())
            return;
        if (!dlgGuard.ptr || !safeLw)
            return;
        const int row = safeLw->currentRow();
        if (targetGraphGuard && row >= 0 && row < presets.size()) {
            targetGraphGuard->applyStylePresetSpec(presets[row]);
            if (appGuard) {
                appGuard->modifiedProject();
                if (GraphInspectorDock *insp = appGuard->graphInspectorDock())
                    insp->refreshAll();
            }
        }
        if (dlgGuard.ptr)
            dlgGuard.ptr->accept();
    });
    QObject::connect(btnOk, &QPushButton::clicked, dlg, [&]() {
        if (!commitAllChanges())
            return;
        if (dlgGuard.ptr)
            dlgGuard.ptr->accept();
    });
    QObject::connect(btnCancel, &QPushButton::clicked, dlg, &QDialog::reject);

    // Wide enough for the whole form where the screen has the room; it scrolls elsewhere.
    dlg->ensurePolished();
    rightColLay->activate();
    const QSize formSize = rightScrollContent->sizeHint();
    QSize wanted = rootLay->totalSizeHint() - rightScroll->sizeHint()
            + QSize(formSize.width() + dlg->style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 4,
                    qMax(formSize.height(), rightScroll->sizeHint().height()));
    if (const QScreen *screen = appGuard ? appGuard->screen() : QGuiApplication::primaryScreen())
        wanted = wanted.boundedTo(screen->availableGeometry().size() * 9 / 10);
    dlg->resize(wanted.expandedTo(QSize(750, 480)));

    dlgGuard.ptr->exec();
    if (appGuard) {
        if (GraphInspectorDock *insp = appGuard->graphInspectorDock())
            insp->refreshAll();
    }
}
