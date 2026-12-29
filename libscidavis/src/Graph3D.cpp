/***************************************************************************
    File                 : Graph3D.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : 3D graph widget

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
#ifdef _MSC_VER
#define NOMINMAX
#endif
#include "Graph3D.h"
#include "ApplicationWindow.h"
#ifdef Q_OS_WIN
#include "OleServer.h"
#include "EmfPaintDevice.h"
#endif
#include "Bar.h"
#include "Cone3D.h"
#include "MyParser.h"
#include "ColorButton.h"
#include "Plot.h"
#include "Spectrogram.h"
#include "core/column/Column.h"
#include "SafeModalDialog.h"

#include <QApplication>
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMessageBox>
#include <QFile>
#include <QFileDialog>
#include <QPrinter>
#include <QPrintDialog>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QPixmap>
#include <QBitmap>
#include <QDateTime>
#include <QCursor>
#include <QImageWriter>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPdfWriter>
#include <QResizeEvent>
#include <QTextStream>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <qwt3d_io_gl2ps.h>
#include <qwt3d_coordsys.h>

#include <gsl/gsl_vector.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <mutex>
#include <stdexcept>
using namespace std;

namespace {

QString escapeGraph3DText(QString s)
{
    s.replace(QStringLiteral("\r\n"), QStringLiteral("<br>"));
    s.replace(QLatin1Char('\r'), QStringLiteral("<br>"));
    s.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    s.replace(QLatin1Char('\t'), QStringLiteral("&#9;"));
    return s;
}

QString unescapeGraph3DText(QString s)
{
    s.replace(QStringLiteral("<br>"), QLatin1String("\n"), Qt::CaseInsensitive);
    s.replace(QStringLiteral("&#9;"), QLatin1String("\t"));
    return s;
}

Spectrogram::ColorMapPreset resolveGraph3DColorMapPreset(const QString &name,
                                                         bool *outGrayScale = nullptr)
{
    if (outGrayScale)
        *outGrayScale = false;
    const QString s = name.trimmed().toLower();
    if (s == QLatin1String("gray") || s == QLatin1String("grey")
        || s == QLatin1String("grayscale") || s == QLatin1String("greyscale")) {
        if (outGrayScale)
            *outGrayScale = true;
        return Spectrogram::PresetGrayScale;
    }
    if (s == QLatin1String("viridis"))
        return Spectrogram::PresetViridis;
    if (s == QLatin1String("magma"))
        return Spectrogram::PresetMagma;
    if (s == QLatin1String("inferno"))
        return Spectrogram::PresetInferno;
    if (s == QLatin1String("plasma"))
        return Spectrogram::PresetPlasma;
    if (s == QLatin1String("cividis"))
        return Spectrogram::PresetCividis;
    if (s == QLatin1String("jet") || s == QLatin1String("rainbow")
        || s == QLatin1String("turbo"))
        return Spectrogram::PresetJet;
    if (s == QLatin1String("bwr") || s == QLatin1String("blue_white_red")
        || s == QLatin1String("bluewhitered") || s == QLatin1String("seismic"))
        return Spectrogram::PresetBlueWhiteRed;
    if (s == QLatin1String("coolwarm") || s == QLatin1String("cool_warm"))
        return Spectrogram::PresetCoolWarm;
    if (s == QLatin1String("default") || s == QLatin1String("legacy"))
        return Spectrogram::PresetLegacyDefault;
    return Spectrogram::PresetViridis;
}

bool isGraph3DNonInteractive(const QObject *context = nullptr)
{
    if (qApp && qApp->property("torigraph_noninteractive").toBool())
        return true;
    return ApplicationWindow::isNonInteractiveContext(context);
}

QFont normalizePlot3DFont(const QFont &font, int fallbackPt = 12)
{
    QFont fnt = font;
    if (fnt.family().trimmed().isEmpty())
        fnt.setFamily(QStringLiteral("Arial"));
    fnt.setBold(false);
    fnt.setWeight(QFont::Normal);
    if (fnt.pointSize() <= 0 && fnt.pointSizeF() <= 0.0 && fnt.pixelSize() <= 0)
        fnt.setPointSize(fallbackPt);
    return fnt;
}

int resolveTableColIndex(Table *table, const QString &spec)
{
    if (!table || spec.isEmpty())
        return -1;

    const int nCols = table->numCols();
    const QString tablePrefix = table->name() + QLatin1Char('_');

    if (spec.startsWith(tablePrefix)) {
        const QString stripped = spec.mid(tablePrefix.length());
        for (int i = 0; i < nCols; ++i) {
            Column *c = table->column(i);
            if (c && c->name() == stripped)
                return i;
        }
    }

    for (int i = 0; i < nCols; ++i) {
        Column *c = table->column(i);
        if (c && c->name() == spec)
            return i;
    }

    if (spec.startsWith(tablePrefix)) {
        const int idx = table->colIndex(spec.mid(tablePrefix.length()));
        if (idx >= 0 && idx < nCols && table->column(idx) != nullptr)
            return idx;
    }

    const int idx = table->colIndex(spec);
    if (idx >= 0 && idx < nCols && table->column(idx) != nullptr)
        return idx;

    return -1;
}

bool parsePlotAssociationColumns(Table *table, const QString &assoc, int &xCol, int &yCol,
                                 int &zCol, bool &isXYZ)
{
    xCol = -1;
    yCol = -1;
    zCol = -1;
    isXYZ = false;
    if (!table || assoc.isEmpty())
        return false;

    const int xTagPos = assoc.indexOf(QLatin1String("(X),"));
    if (xTagPos <= 0)
        return false;

    const QString xSpec = assoc.left(xTagPos);
    const QString restAfterX = assoc.mid(xTagPos + 4);

    if (restAfterX.endsWith(QLatin1String("(Z)"))) {
        isXYZ = true;
        const int yTagPos = restAfterX.indexOf(QLatin1String("(Y),"));
        if (yTagPos <= 0)
            return false;
        const QString ySpec = restAfterX.left(yTagPos);
        const QString zSpec =
                restAfterX.mid(yTagPos + 4, restAfterX.length() - (yTagPos + 4) - 3);
        xCol = resolveTableColIndex(table, xSpec);
        yCol = resolveTableColIndex(table, ySpec);
        zCol = resolveTableColIndex(table, zSpec);
        return (xCol >= 0 && yCol >= 0 && zCol >= 0);
    }

    if (restAfterX.endsWith(QLatin1String("(Y)"))) {
        isXYZ = false;
        const QString ySpec = restAfterX.left(restAfterX.length() - 3);
        xCol = resolveTableColIndex(table, xSpec);
        yCol = resolveTableColIndex(table, ySpec);
        return (xCol >= 0 && yCol >= 0);
    }

    return false;
}

//! True when lo..hi has no width to draw. Relative to the values, so that data of any
//! magnitude (1e-15 as well as 1e15) is treated alike.
bool isFlatRange(double lo, double hi)
{
    return !(hi - lo > 1e-12 * qMax(std::fabs(lo), std::fabs(hi)));
}

//! Makes lo..hi drawable: a flat range is widened around its value.
void widenFlatRange(double &lo, double &hi)
{
    if (!std::isfinite(lo) || !std::isfinite(hi) || hi < lo) {
        lo = 0.0;
        hi = 1.0;
    } else if (isFlatRange(lo, hi)) {
        const double pad = (lo != 0.0) ? 0.1 * std::fabs(lo) : 0.5;
        const double low = lo - pad, high = hi + pad;
        if (std::isfinite(low))
            lo = low;
        if (std::isfinite(high))
            hi = high;
    }
}

struct UserFunctionErrorState
{
    QString lastReportedKey;
    QString pendingError;
};

std::mutex &userFunctionErrorMutex()
{
    static std::mutex s_mutex;
    return s_mutex;
}

QHash<const UserFunction *, UserFunctionErrorState> &userFunctionErrorStates()
{
    static QHash<const UserFunction *, UserFunctionErrorState> s_states;
    return s_states;
}

} // namespace

UserFunction::UserFunction(const QString &s, SurfacePlot &pw) : Function(pw)
{
    formula = s;
}

double UserFunction::operator()(double x, double y)
{
    if (formula.isEmpty())
        return 0.0;

    MyParser parser;
    double result = 0.0;
    try {
        parser.DefineVar(_T("x"), &x);
        parser.DefineVar(_T("y"), &y);

        parser.SetExpr(formula);
        result = parser.Eval();
    } catch (mu::ParserError &e) {
        const QString msg = QStringFromString(e.GetMsg());
        const QString key = formula + QLatin1Char('\0') + msg;
        std::lock_guard<std::mutex> lock(userFunctionErrorMutex());
        UserFunctionErrorState &st = userFunctionErrorStates()[this];
        if (st.lastReportedKey != key) {
            st.lastReportedKey = key;
            st.pendingError = msg;
        }
    }
    return result;
}

UserFunction::~UserFunction()
{
    std::lock_guard<std::mutex> lock(userFunctionErrorMutex());
    userFunctionErrorStates().remove(this);
}

//! Gap between the ticks and the numbers of the axes in pixels
static constexpr int kNumbersDist = 6;

Graph3D::Graph3D(const QString &label, QWidget *parent, const char *name, Qt::WindowFlags f)
    : MyWidget(label, parent, name, f)
{
    initPlot();
}

void Graph3D::initPlot()
{
    worksheet = nullptr;
    d_matrix = nullptr;
    plotAssociation = QString();

    QDateTime dt = QDateTime::currentDateTime();
    setBirthDate(QLocale().toString(dt));

    color_map = QString();
    animation_redraw_wait = 50;
    d_timer = new QTimer(this);
    connect(d_timer, SIGNAL(timeout()), this, SLOT(rotate()));
    ignoreFonts = false;

    QWidget *d_main_widget = new QWidget();
    d_main_widget->setObjectName(QStringLiteral("Graph3DContainer"));
    d_main_widget->setAccessibleName(tr("3D Plot Container"));
    auto *containerLayout = new QVBoxLayout(d_main_widget);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(0);

    sp = new SurfacePlot(d_main_widget);
    sp->setObjectName(QStringLiteral("Graph3DSurfacePlot"));
    sp->setAccessibleName(tr("3D Surface Plot Canvas"));
    sp->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    sp->resize(500, 400);
    containerLayout->addWidget(sp);
    sp->installEventFilter(this);

    d_fallback_overlay = new QLabel(d_main_widget);
    d_fallback_overlay->setObjectName(QStringLiteral("Graph3DFallbackOverlay"));
    d_fallback_overlay->setAccessibleName(tr("3D Plot Software View"));
    d_fallback_overlay->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    d_fallback_overlay->setAlignment(Qt::AlignCenter);
    d_fallback_overlay->setGeometry(sp->geometry());
    d_fallback_overlay->hide();
    sp->setRotation(30, 0, 15);
    sp->setScale(1, 1, 1);
    sp->setShift(0.15, 0, 0);
    sp->setZoom(0.9);
    sp->setOrtho(false);

    smoothMesh = true;
    sp->setSmoothMesh(smoothMesh);

    d_autoscale = true;

    title = QString();
    sp->setTitle(title);

    titleCol = QColor(Qt::black);
    sp->setTitleColor(Qt2GL(titleCol));

    titleFnt = QFont("Arial", 14, QFont::Normal, false);
    titleFnt.setBold(false);

    sp->setTitleFont(titleFnt.family(), titleFnt.pointSize(), titleFnt.weight(), titleFnt.italic());

    axesCol = QColor(Qt::black);
    labelsCol = QColor(Qt::black);
    numCol = QColor(Qt::black);
    meshCol = QColor(Qt::black);
    gridCol = QColor(Qt::black);
    sp->coordinates()->setGridLinesColor(Qt2GL(gridCol));
    bgCol = QColor(255, 255, 255);
    fromColor = QColor(Qt::red);
    toColor = QColor(Qt::blue);

    col_ = 0;

    legendOn = false;
    legendMajorTicks = 5;
    sp->showColorLegend(legendOn);
    sp->legend()->setAutoScale(true);
    sp->legend()->setMajors(legendMajorTicks);
    sp->legend()->setNumberFont(QFont("Arial", 10, QFont::Normal, false));
    sp->legend()->setTitleFont("Arial", 10, QFont::Normal);

    labelsDist = 18;
    d_base_zoom = 1.0;

    scaleType = QVector<int>(3);
    for (int j = 0; j < 3; j++)
        scaleType[j] = 0;

    pointStyle = None;
    func = 0;
    alpha = 1.0;
    d_applied_alpha = 1.0;
    barsRad = 0.007;
    pointSize = 5;
    smooth = false;
    crossHairRad = 0.03, crossHairLineWidth = 2;
    crossHairSmooth = true, crossHairBoxed = false;
    conesQuality = 32;
    conesRad = 0.5;

    style_ = NOPLOT;
    this->setWidget(d_main_widget);
    initCoord();

    connect(sp, SIGNAL(rotationChanged(double, double, double)), this,
            SLOT(rotationChanged(double, double, double)));
    connect(sp, SIGNAL(zoomChanged(double)), this, SLOT(zoomChanged(double)));
    connect(sp, SIGNAL(scaleChanged(double, double, double)), this,
            SLOT(scaleChanged(double, double, double)));
    connect(sp, SIGNAL(shiftChanged(double, double, double)), this,
            SLOT(shiftChanged(double, double, double)));
}

void Graph3D::initCoord()
{
    sp->makeCurrent();
    for (unsigned i = 0; i != sp->coordinates()->axes.size(); ++i) {
        sp->coordinates()->axes[i].setMajors(5);
        sp->coordinates()->axes[i].setMinors(5);
    }

    QString s = tr("X axis");
    sp->coordinates()->axes[X1].setLabelString(s);
    sp->coordinates()->axes[X2].setLabelString(s);
    sp->coordinates()->axes[X3].setLabelString(s);
    sp->coordinates()->axes[X4].setLabelString(s);
    labels << s;

    s = tr("Y axis");
    sp->coordinates()->axes[Y1].setLabelString(s);
    sp->coordinates()->axes[Y2].setLabelString(s);
    sp->coordinates()->axes[Y3].setLabelString(s);
    sp->coordinates()->axes[Y4].setLabelString(s);
    labels << s;

    s = tr("Z axis");
    sp->coordinates()->axes[Z1].setLabelString(s);
    sp->coordinates()->axes[Z2].setLabelString(s);
    sp->coordinates()->axes[Z3].setLabelString(s);
    sp->coordinates()->axes[Z4].setLabelString(s);
    labels << s;

    sp->setCoordinateStyle(BOX);
    sp->coordinates()->setNumberFont(QFont("Arial", 11, QFont::Normal, false));
    sp->coordinates()->setLabelFont(QFont("Arial", 12, QFont::Normal, false));
    sp->coordinates()->setAutoScale(true);
    sp->coordinates()->adjustNumbers(kNumbersDist);
    sp->coordinates()->adjustLabels(labelsDist);
}

void Graph3D::addFunction(const QString &s, double xl, double xr, double yl, double yr, double zl,
                          double zr)
{
    std::fill(std::begin(d_userRange), std::end(d_userRange), UserRange());
    sp->makeCurrent();
    if (this->width() > 100 && this->height() > 100)
        sp->resize(this->size());

    delete func;
    func = nullptr;
    worksheet.clear();
    d_matrix.clear();
    func = new UserFunction(s, *sp);

    func->setMesh(41, 31);
    func->setDomain(xl, xr, yl, yr);
    func->setMinZ(zl);
    func->setMaxZ(zr);
    func->create();

    QString pendingErr;
    {
        std::lock_guard<std::mutex> lock(userFunctionErrorMutex());
        auto it = userFunctionErrorStates().find(func);
        if (it != userFunctionErrorStates().end() && !it->pendingError.isEmpty()) {
            pendingErr = it->pendingError;
            it->pendingError.clear();
        }
    }
    if (!pendingErr.isEmpty() && !isGraph3DNonInteractive(this)) {
        QPointer<Graph3D> self(this);
        SafeModal::critical(this, QObject::tr("Input function error"), pendingErr);
        if (!self)
            return;
    }

    if (!sp || !func)
        return;

    sp->legend()->setLimits(zl, zr);

    if (sp->plotStyle() == NOPLOT) {
        sp->setPlotStyle(FILLED);
        style_ = FILLED;
        pointStyle = None;
    }
    sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
    findBestLayout();
}

void Graph3D::insertFunction(const QString &s, double xl, double xr, double yl, double yr,
                             double zl, double zr)
{
    QPointer<Graph3D> self(this);
    addFunction(s, xl, xr, yl, yr, zl, zr);
    if (!self)
        return;
    self->update();
}

void Graph3D::addData(Table *table, int xcol, int ycol)
{
    if (!table)
        return;
    Column *xColPtr = table->column(xcol);
    Column *yColPtr = table->column(ycol);
    if (!xColPtr || !yColPtr)
        return;

    const bool first_time = !worksheet;
    worksheet = table;
    std::fill(std::begin(d_userRange), std::end(d_userRange), UserRange());
    int r = table->numRows();
    int i, xmesh = 0;
    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !xColPtr->isMasked(i)
            && !yColPtr->isMasked(i) && std::isfinite(table->cell(i, xcol))
            && std::isfinite(table->cell(i, ycol))) {
            xmesh++;
        }
    }

    // qwtplot3d spaces the grid by (max - min) / (points - 1): with fewer than two points the
    // vertices become NaN (and the axis autoscaler may never return). Same as updateDataXY().
    // The ribbon is drawn as a filled mesh once the table has two points (resetNonEmptyStyle()).
    if (xmesh < 2) {
        if (style_ == NOPLOT)
            style_ = FILLEDMESH;
        sp->setPlotStyle(NOPLOT);
        update();
        return;
    }

    double minx = std::numeric_limits<double>::infinity(), miny = minx;
    double maxx = -minx, maxy = -minx;
    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !xColPtr->isMasked(i)
            && !yColPtr->isMasked(i)) {
            const double xv = table->cell(i, xcol);
            const double yv = table->cell(i, ycol);
            if (!std::isfinite(xv) || !std::isfinite(yv))
                continue;
            minx = std::min(minx, xv);
            maxx = std::max(maxx, xv);
            miny = std::min(miny, yv);
            maxy = std::max(maxy, yv);
        }
    }

    const double quarterMax = 0.25 * std::numeric_limits<double>::max();
    if (!std::isfinite(minx) || !std::isfinite(maxx)) {
        minx = 0.0;
        maxx = 1.0;
    } else if (maxx <= minx) {
        widenFlatRange(minx, maxx);
    } else if (!std::isfinite(maxx - minx)) {
        minx = std::max(minx, -quarterMax);
        maxx = std::min(maxx, quarterMax);
    }
    if (!std::isfinite(miny) || !std::isfinite(maxy)) {
        miny = 0.0;
        maxy = 1.0;
    }
    const double ySpan = std::fabs(maxy - miny);
    const double scaledSpan =
            std::isfinite(ySpan) ? (0.6 * ySpan) : std::fabs(0.6 * maxy - 0.6 * miny);
    // The ribbon is 0.6 times as wide as its values span (or are, when they are all equal).
    const double maxz = !std::isfinite(scaledSpan)
            ? quarterMax
            : (scaledSpan > 0.0 ? scaledSpan : (maxy != 0.0 ? 0.6 * std::fabs(maxy) : 0.6));
    double legMin = std::isfinite(ySpan) ? miny : std::max(miny, -quarterMax);
    double legMax = std::isfinite(ySpan) ? maxy : std::min(maxy, quarterMax);
    widenFlatRange(legMin, legMax);
    sp->makeCurrent();
    sp->legend()->setLimits(legMin, legMax);
    loadTableRows(table, xcol, -1, ycol, 0.0, maxz);
    sp->createCoordinateSystem(Triple(minx, 0.0, sp->hull().minVertex.z),
                               Triple(maxx, maxz, sp->hull().maxVertex.z));
    resetNonEmptyStyle(); // a NOPLOT left by an earlier degenerate table draws again

    if (d_autoscale || first_time)
        findBestLayout();
}

void Graph3D::addData(Table *table, const QString &colName)
{
    if (!table)
        return;
    int ycol = resolveTableColIndex(table, colName);
    if (ycol < 0)
        return;
    int xcol = table->colX(ycol);
    if (xcol < 0 || !table->column(xcol) || !table->column(ycol))
        return;

    plotAssociation = table->colName(xcol) + "(X)," + table->colName(ycol) + "(Y)";

    addData(table, xcol, ycol);
}

void Graph3D::addData(Table *table, const QString &xColName, const QString &yColName)
{
    if (!table)
        return;
    int xcol = resolveTableColIndex(table, xColName);
    int ycol = resolveTableColIndex(table, yColName);
    if (xcol < 0 || ycol < 0 || !table->column(xcol) || !table->column(ycol))
        return;

    plotAssociation = table->colName(xcol) + "(X)," + table->colName(ycol) + "(Y)";

    addData(table, xcol, ycol);
}

void Graph3D::changeMatrix(Matrix *m)
{
    if (!m || d_matrix == m)
        return;

    addMatrixData(m);
}

void Graph3D::addMatrixData(Matrix *m)
{
    if (!m || d_matrix == m)
        return;

    int cols = m->numCols();
    int rows = m->numRows();

    bool first_time = false;
    if (!d_matrix)
        first_time = true;

    std::fill(std::begin(d_userRange), std::end(d_userRange), UserRange());

    // Associate the plot with the matrix even when it cannot be drawn yet, so that it follows
    // the matrix (updateMatrixData()) and the association is saved with the project.
    d_matrix = m;
    plotAssociation = "matrix<" + QString(m->name()) + ">";

    // qwtplot3d needs two grid lines along each axis (it spaces them by range / (n - 1)).
    // Leave the plot empty until the matrix has them (same as updateMatrixData()).
    if (cols < 2 || rows < 2) {
        sp->makeCurrent();
        sp->setPlotStyle(NOPLOT);
        update();
        return;
    }

    // loadFromData() takes data[x index][y index]: x runs along the matrix columns.
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
    double **data_matrix = Matrix::allocateMatrixData(cols, rows);
    for (int c = 0; c < cols; c++) {
        for (int r = 0; r < rows; r++) {
            const double v = m->cell(r, c);
            data_matrix[c][r] = std::isfinite(v) ? v : kNaN;
        }
    }

    sp->makeCurrent();
    resetNonEmptyStyle(); // e.g. "Change matrix" away from a matrix that had shrunk to one row
    sp->loadFromData(data_matrix, cols, rows, m->xStart(), m->xEnd(), m->yStart(), m->yEnd());

    double start, end;
    sp->coordinates()->axes[Z1].limits(start, end);
    if (!std::isfinite(start) || !std::isfinite(end) || start > end) {
        start = 0.0;
        end = 1.0;
    }
    sp->legend()->setLimits(start, end);
    sp->legend()->setMajors(legendMajorTicks);
    followAutoZRange(start, end);

    Matrix::freeMatrixData(data_matrix, cols);

    if (d_autoscale || first_time)
        findBestLayout();
    update();
}

void Graph3D::addMatrixData(Matrix *m, double xl, double xr, double yl, double yr, double zl,
                            double zr)
{
    if (!m)
        return;
    d_matrix = m;
    plotAssociation = "matrix<" + QString(m->name()) + ">";

    updateScalesFromMatrix(xl, xr, yl, yr, zl, zr);
    // Used when a project is reopened or a plot is cloned: findBestLayout() is not called, so
    // take the base zoom from the loaded data, as the plot did when it was created (the saved
    // zoom is relative to it).
    updateBaseZoom();
}

void Graph3D::addData(Table *table, const QString &xColName, const QString &yColName, double xl,
                      double xr, double yl, double yr, double zl, double zr)
{
    if (!table)
        return;
    int xcol = resolveTableColIndex(table, xColName);
    int ycol = resolveTableColIndex(table, yColName);
    Column *xColPtr = table->column(xcol);
    Column *yColPtr = table->column(ycol);
    if (!xColPtr || !yColPtr)
        return;

    worksheet = table;
    int r = table->numRows();
    plotAssociation = table->colName(xcol) + "(X)," + table->colName(ycol) + "(Y)";

    int i, xmesh = 0;
    double xv, yv;

    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !xColPtr->isMasked(i)
            && !yColPtr->isMasked(i)) {
            xv = table->cell(i, xcol);
            yv = table->cell(i, ycol);
            if (std::isfinite(xv) && std::isfinite(yv) && xv >= xl && xv <= xr)
                xmesh++;
        }
    }

    // Fewer than two points in the X range cannot be drawn as a ribbon (qwtplot3d spaces the
    // grid by range / (points - 1), so one point gives NaN vertices): keep the axes but leave
    // the plot empty until updateScales() / updateData() finds two points again.
    if (xmesh < 2) {
        if (style_ == NOPLOT)
            style_ = FILLEDMESH;
        sp->makeCurrent();
        sp->setPlotStyle(NOPLOT);
        sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
        sp->legend()->setLimits(zl, zr);
        sp->legend()->setMajors(legendMajorTicks);
        return;
    }

    sp->makeCurrent();
    resetNonEmptyStyle();
    loadTableRows(table, xcol, -1, ycol, yl, yr);
    sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
    sp->legend()->setLimits(zl, zr);
    sp->legend()->setMajors(legendMajorTicks);
    updateBaseZoom(); // reopen / clone: the saved zoom is relative to this base
}

void Graph3D::insertNewData(Table *table, const QString &colName)
{
    if (!table)
        return;
    int zCol = resolveTableColIndex(table, colName);
    if (zCol < 0)
        return;
    int yCol = table->colY(zCol);
    int xCol = table->colX(zCol);
    if (xCol < 0 || yCol < 0 || !table->column(xCol) || !table->column(yCol)
        || !table->column(zCol))
        return;

    addData(table, xCol, yCol, zCol, Trajectory);
    update();
}

void Graph3D::changeDataColumn(Table *table, const QString &colName)
{
    if (!table)
        return;
    int zCol = resolveTableColIndex(table, colName);
    if (zCol < 0)
        return;
    int yCol = table->colY(zCol);
    int xCol = table->colX(zCol);
    if (xCol < 0 || yCol < 0 || !table->column(xCol) || !table->column(yCol)
        || !table->column(zCol))
        return;

    worksheet = table;
    std::fill(std::begin(d_userRange), std::end(d_userRange), UserRange());
    plotAssociation = table->colName(xCol) + "(X)," + table->colName(yCol) + "(Y),"
            + table->colName(zCol) + "(Z)";

    const QVector<double> ticks = relativeTickLengths();
    updateDataXYZ(table, xCol, yCol, zCol);
    finishDataUpdate(ticks);
}

void Graph3D::addData(Table *table, int xCol, int yCol, int zCol, int type)
{
    if (!table)
        return;
    Column *xColPtr = table->column(xCol);
    Column *yColPtr = table->column(yCol);
    Column *zColPtr = table->column(zCol);
    if (!xColPtr || !yColPtr || !zColPtr)
        return;

    const bool first_time = !worksheet;
    worksheet = table;
    std::fill(std::begin(d_userRange), std::end(d_userRange), UserRange());
    int r = table->numRows();

    QString s = table->colName(xCol) + "(X),";
    s += table->colName(yCol) + "(Y),";
    s += table->colName(zCol) + "(Z)";
    plotAssociation = s;

    int i, j, columns = 0;
    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !zColPtr->isInvalid(i)
            && !xColPtr->isMasked(i) && !yColPtr->isMasked(i) && !zColPtr->isMasked(i)) {
            const double xv = table->cell(i, xCol);
            const double yv = table->cell(i, yCol);
            const double zv = table->cell(i, zCol);
            if (std::isfinite(xv) && std::isfinite(yv) && std::isfinite(zv))
                columns++;
        }
    }

    if (columns == 0) {
        if (type == Scatter) {
            pointStyle = Dots;
            style_ = Qwt3D::USER;
        } else if (type == Trajectory) {
            legendOn = false;
            sp->showColorLegend(legendOn);
            if (style_ == NOPLOT)
                style_ = FILLEDMESH;
        } else {
            pointStyle = VerticalBars;
            style_ = Qwt3D::USER;
        }
        sp->makeCurrent();
        sp->setPlotStyle(NOPLOT);
        update();
        return;
    }

    Qwt3D::Triple **data = allocateData(columns, 2);
    for (j = 0; j < 2; j++) {
        int k = 0;
        for (i = 0; i < r && k < columns; i++) {
            if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !zColPtr->isInvalid(i)
                && !xColPtr->isMasked(i) && !yColPtr->isMasked(i) && !zColPtr->isMasked(i)) {
                double xv = table->cell(i, xCol);
                double yv = table->cell(i, yCol);
                double zv = table->cell(i, zCol);
                if (!std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(zv))
                    continue;

                data[k][j] = Triple(xv, yv, zv);
                k++;
            }
        }
    }

    sp->makeCurrent();
    sp->loadFromData(data, columns, 2, false, false);

    double start, end;
    sp->coordinates()->axes[Z1].limits(start, end);
    if (!std::isfinite(start) || !std::isfinite(end) || start > end) {
        start = 0.0;
        end = 1.0;
    }
    sp->legend()->setLimits(start, end);
    sp->legend()->setMajors(legendMajorTicks);

    if (type == Scatter) {
        Dot d(pointSize, smooth);
        sp->setPlotStyle(d);
        pointStyle = Dots;
        style_ = Qwt3D::USER;
    } else if (type == Trajectory) {
        pointStyle = None;
        if (style_ == NOPLOT)
            style_ = FILLEDMESH;
        sp->setPlotStyle(style_);
        legendOn = false;
        sp->showColorLegend(legendOn);
    } else {
        sp->setPlotStyle(Bar(barsRad));
        pointStyle = VerticalBars;
        style_ = Qwt3D::USER;
        followAutoZRange(start, end);
    }

    if (d_autoscale || first_time)
        findBestLayout();
    deleteData(data, columns);
}

void Graph3D::addData(Table *table, int xCol, int yCol, int zCol, double xl, double xr, double yl,
                      double yr, double zl, double zr)
{
    if (!table)
        return;
    Column *xColPtr = table->column(xCol);
    Column *yColPtr = table->column(yCol);
    Column *zColPtr = table->column(zCol);
    if (!xColPtr || !yColPtr || !zColPtr)
        return;

    worksheet = table;
    int r = table->numRows();

    QString s = table->colName(xCol) + "(X),";
    s += table->colName(yCol) + "(Y),";
    s += table->colName(zCol) + "(Z)";
    plotAssociation = s;

    int i, columns = 0;
    double xv, yv;
    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !zColPtr->isInvalid(i)
            && !xColPtr->isMasked(i) && !yColPtr->isMasked(i) && !zColPtr->isMasked(i)) {
            xv = table->cell(i, xCol);
            yv = table->cell(i, yCol);
            const double zv = table->cell(i, zCol);
            if (std::isfinite(xv) && std::isfinite(yv) && std::isfinite(zv) && xv >= xl && xv <= xr
                && yv >= yl && yv <= yr)
                columns++;
        }
    }

    if (columns == 0) {
        if (style_ == NOPLOT)
            style_ = FILLEDMESH;
        sp->makeCurrent();
        sp->setPlotStyle(NOPLOT);
        sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
        sp->legend()->setLimits(zl, zr);
        sp->legend()->setMajors(legendMajorTicks);
        updateBaseZoom();
        return;
    }

    sp->makeCurrent();
    resetNonEmptyStyle();
    loadTableRows(table, xCol, yCol, zCol);
    sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
    sp->legend()->setLimits(zl, zr);
    sp->legend()->setMajors(legendMajorTicks);
    updateBaseZoom(); // reopen / clone: the saved zoom is relative to this base
}

void Graph3D::loadTableRows(Table *table, int xCol, int yCol, int zCol, double yl, double yr)
{
    Column *xColPtr = table->column(xCol);
    Column *yColPtr = yCol >= 0 ? table->column(yCol) : nullptr;
    Column *zColPtr = table->column(zCol);
    QVector<Triple> points;
    for (int i = 0; i < table->numRows(); i++) {
        if (xColPtr->isInvalid(i) || xColPtr->isMasked(i) || zColPtr->isInvalid(i)
            || zColPtr->isMasked(i) || (yColPtr && (yColPtr->isInvalid(i) || yColPtr->isMasked(i))))
            continue;
        const Triple t(table->cell(i, xCol), yColPtr ? table->cell(i, yCol) : yl,
                       table->cell(i, zCol));
        if (std::isfinite(t.x) && std::isfinite(t.y) && std::isfinite(t.z))
            points.append(t);
    }
    if (points.isEmpty())
        return;

    Qwt3D::Triple **data = allocateData(points.size(), 2);
    for (int k = 0; k < points.size(); k++) {
        data[k][0] = data[k][1] = points[k];
        if (!yColPtr)
            data[k][1].y = yr;
    }
    sp->loadFromData(data, points.size(), 2, false, false);
    deleteData(data, points.size());
}

void Graph3D::updateData(Table *table)
{
    if (func || d_matrix || !table)
        return;
    if (worksheet && worksheet != table)
        return;

    int xCol = -1, yCol = -1, zCol = -1;
    bool isXYZ = false;
    if (!parsePlotAssociationColumns(table, plotAssociation, xCol, yCol, zCol, isXYZ))
        return;

    const QVector<double> ticks = relativeTickLengths();
    if (isXYZ)
        updateDataXYZ(table, xCol, yCol, zCol);
    else
        updateDataXY(table, xCol, yCol);

    finishDataUpdate(ticks);
    update();
}

bool Graph3D::plottedColumns(int &xCol, int &yCol, int &zCol)
{
    bool isXYZ = false;
    if (!parsePlotAssociationColumns(worksheet, plotAssociation, xCol, yCol, zCol, isXYZ))
        return false;
    if (!isXYZ) { // a ribbon draws its values as Z
        zCol = yCol;
        yCol = -1;
    }
    return true;
}

void Graph3D::updateDataXY(Table *table, int xCol, int yCol)
{
    if (!table)
        return;
    Column *xColPtr = table->column(xCol);
    Column *yColPtr = table->column(yCol);
    if (!xColPtr || !yColPtr)
        return;

    int r = table->numRows();
    int i, xmesh = 0;

    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !xColPtr->isMasked(i)
            && !yColPtr->isMasked(i) && std::isfinite(table->cell(i, xCol))
            && std::isfinite(table->cell(i, yCol)))
            xmesh++;
    }

    if (xmesh < 2) {
        sp->setPlotStyle(NOPLOT);
        update();
        return;
    }

    double minx = std::numeric_limits<double>::infinity(), minz = minx;
    double maxx = -minx, maxz = -minx;
    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !xColPtr->isMasked(i)
            && !yColPtr->isMasked(i)) {
            const double xv = table->cell(i, xCol);
            const double yv = table->cell(i, yCol);
            if (!std::isfinite(xv) || !std::isfinite(yv))
                continue;
            minx = std::min(minx, xv);
            maxx = std::max(maxx, xv);
            minz = std::min(minz, yv);
            maxz = std::max(maxz, yv);
        }
    }

    const double quarterMax = 0.25 * std::numeric_limits<double>::max();
    if (!std::isfinite(minx) || !std::isfinite(maxx)) {
        minx = 0.0;
        maxx = 1.0;
    } else if (minx == maxx) {
        widenFlatRange(minx, maxx);
    } else if (!std::isfinite(maxx - minx)) {
        minx = std::max(minx, -quarterMax);
        maxx = std::min(maxx, quarterMax);
    }
    if (!std::isfinite(minz) || !std::isfinite(maxz)) {
        minz = 0.0;
        maxz = 1.0;
    } else if (!std::isfinite(maxz - minz)) {
        minz = std::max(minz, -quarterMax);
        maxz = std::min(maxz, quarterMax);
    }
    double miny = 0.0, maxy = 1.0;

    sp->makeCurrent();
    resetNonEmptyStyle();
    sp->coordinates()->axes[Y1].limits(miny, maxy); // actual Y scale limits
    if (!std::isfinite(miny) || !std::isfinite(maxy)) {
        miny = 0.0;
        maxy = 1.0;
    } else if (!std::isfinite(maxy - miny)) {
        miny = std::max(miny, -quarterMax);
        maxy = std::min(maxy, quarterMax);
    }
    loadTableRows(table, xCol, -1, yCol, miny, maxy);
    sp->createCoordinateSystem(Triple(minx, miny, sp->hull().minVertex.z),
                               Triple(maxx, maxy, sp->hull().maxVertex.z));
    widenFlatRange(minz, maxz);
    sp->legend()->setLimits(minz, maxz);
    sp->legend()->setMajors(legendMajorTicks);
}

void Graph3D::updateDataXYZ(Table *table, int xCol, int yCol, int zCol)
{
    if (!table)
        return;
    Column *xColPtr = table->column(xCol);
    Column *yColPtr = table->column(yCol);
    Column *zColPtr = table->column(zCol);
    if (!xColPtr || !yColPtr || !zColPtr)
        return;

    int r = table->numRows();
    int i, j, columns = 0;

    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !zColPtr->isInvalid(i)
            && !xColPtr->isMasked(i) && !yColPtr->isMasked(i) && !zColPtr->isMasked(i)) {
            const double xv = table->cell(i, xCol);
            const double yv = table->cell(i, yCol);
            const double zv = table->cell(i, zCol);
            if (std::isfinite(xv) && std::isfinite(yv) && std::isfinite(zv))
                columns++;
        }
    }

    if (columns == 0) { // one point is drawn, as in addData()
        sp->setPlotStyle(NOPLOT);
        update();
        return;
    }

    Qwt3D::Triple **data = allocateData(columns, 2);
    gsl_vector *z = gsl_vector_alloc(columns);
    if (!data || !z) {
        if (z)
            gsl_vector_free(z);
        if (data)
            deleteData(data, columns);
        return;
    }

    for (j = 0; j < 2; j++) {
        int k = 0;
        for (i = 0; i < r && k < columns; i++) {
            if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !zColPtr->isInvalid(i)
                && !xColPtr->isMasked(i) && !yColPtr->isMasked(i) && !zColPtr->isMasked(i)) {
                double xv = table->cell(i, xCol);
                double yv = table->cell(i, yCol);
                double zv = table->cell(i, zCol);
                if (!std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(zv))
                    continue;

                gsl_vector_set(z, k, zv);
                data[k][j] = Triple(xv, yv, zv);
                k++;
            }
        }
    }

    double minz = gsl_vector_min(z);
    double maxz = gsl_vector_max(z);
    gsl_vector_free(z);

    sp->makeCurrent();
    resetNonEmptyStyle();

    sp->loadFromData(data, columns, 2, false, false);
    widenFlatRange(minz, maxz);
    sp->legend()->setLimits(minz, maxz);
    sp->legend()->setMajors(legendMajorTicks);

    deleteData(data, columns);
}

void Graph3D::updateMatrixData(Matrix *m)
{
    if (!m)
        return;
    int cols = m->numCols();
    int rows = m->numRows();
    // Fewer than two rows or columns cannot be drawn as a surface (see addMatrixData()).
    if (cols < 2 || rows < 2) {
        sp->setPlotStyle(NOPLOT);
        update();
        return;
    }

    // loadFromData() takes data[x index][y index]: x runs along the matrix columns.
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
    double **data = Matrix::allocateMatrixData(cols, rows);
    for (int c = 0; c < cols; c++) {
        for (int r = 0; r < rows; r++) {
            const double v = m->cell(r, c);
            data[c][r] = std::isfinite(v) ? v : kNaN;
        }
    }

    const QVector<double> ticks = relativeTickLengths();
    sp->makeCurrent();
    resetNonEmptyStyle();
    sp->loadFromData(data, cols, rows, m->xStart(), m->xEnd(), m->yStart(), m->yEnd());

    Qwt3D::Axis z_axis = sp->coordinates()->axes[Z1];
    double start, end;
    z_axis.limits(start, end);
    if (!std::isfinite(start) || !std::isfinite(end) || start > end) {
        start = 0.0;
        end = 1.0;
    }

    sp->legend()->setLimits(start, end);
    sp->legend()->setMajors(legendMajorTicks);

    Matrix::freeMatrixData(data, cols);
    finishDataUpdate(ticks);
    update();
}

void Graph3D::resetNonEmptyStyle()
{
    if (sp->plotStyle() != Qwt3D::NOPLOT)
        return; // the plot was not previousely emptied

    // style_ is NOPLOT when no style was ever chosen (a plot that was empty from the start, or a
    // ribbon / trajectory that kept qwtplot3d's default): draw it as qwtplot3d's default
    // filled mesh instead of setting NOPLOT again and staying blank for good.
    if (style_ == Qwt3D::NOPLOT)
        style_ = Qwt3D::FILLEDMESH;

    if (style_ == Qwt3D::USER) { // reseting the right user plot style
        switch (pointStyle) {
        case None:
            break;

        case Dots:
            sp->setPlotStyle(Dot(pointSize, smooth));
            break;

        case VerticalBars:
            sp->setPlotStyle(Bar(barsRad));
            break;

        case HairCross:
            sp->setPlotStyle(
                    CrossHair(crossHairRad, crossHairLineWidth, crossHairSmooth, crossHairBoxed));
            break;

        case Cones:
            sp->setPlotStyle(Cone3D(conesRad, conesQuality));
            break;
        }
    } else
        sp->setPlotStyle(style_);
}

UserFunction *Graph3D::userFunction()
{
    if (func)
        return func;
    else
        return 0;
}

void Graph3D::update()
{
    d_gl_data_synced = false;
    if (sp && sp->context() && sp->isValid()) {
        sp->makeCurrent();
        resetAxesLabels();
        sp->updateData();
        d_gl_data_synced = true;
    } else {
        resetAxesLabels();
        if (sp)
            sp->updateData();
    }
    if (sp)
        sp->update();
    scheduleLiveFallbackRefresh();
}

void Graph3D::adjustLabels(int val)
{
    if (labelsDist != val) {
        labelsDist = val;
        sp->coordinates()->adjustLabels(val);
        sp->makeCurrent();
        sp->update();
    }
    emit modified();
}

QFont Graph3D::numbersFont()
{
    return sp->coordinates()->axes[X1].numberFont();
}

void Graph3D::setNumbersFont(const QFont &font)
{
    QFont fnt = font;
    if (fnt.family().trimmed().isEmpty())
        fnt.setFamily("Arial");
    sp->coordinates()->setNumberFont(fnt);
    sp->legend()->setNumberFont(fnt);
    sp->makeCurrent();
    sp->update();
}

void Graph3D::setNumbersFont(const QStringList &lst)
{
    if (lst.size() < 5)
        return;
    QFont fnt = QFont(lst[1], lst[2].toInt(), lst[3].toInt(), lst[4].toInt());
    if (fnt.family().trimmed().isEmpty())
        fnt.setFamily("Arial");
    sp->coordinates()->setNumberFont(fnt);
    sp->legend()->setNumberFont(fnt);
}

void Graph3D::setXAxisLabelFont(const QFont &font)
{
    const QFont fnt = normalizePlot3DFont(font);
    sp->coordinates()->axes[X1].setLabelFont(fnt);
    sp->coordinates()->axes[X2].setLabelFont(fnt);
    sp->coordinates()->axes[X3].setLabelFont(fnt);
    sp->coordinates()->axes[X4].setLabelFont(fnt);
}

void Graph3D::setYAxisLabelFont(const QFont &font)
{
    const QFont fnt = normalizePlot3DFont(font);
    sp->coordinates()->axes[Y1].setLabelFont(fnt);
    sp->coordinates()->axes[Y2].setLabelFont(fnt);
    sp->coordinates()->axes[Y3].setLabelFont(fnt);
    sp->coordinates()->axes[Y4].setLabelFont(fnt);
}

void Graph3D::setZAxisLabelFont(const QFont &font)
{
    const QFont fnt = normalizePlot3DFont(font);
    sp->coordinates()->axes[Z1].setLabelFont(fnt);
    sp->coordinates()->axes[Z2].setLabelFont(fnt);
    sp->coordinates()->axes[Z3].setLabelFont(fnt);
    sp->coordinates()->axes[Z4].setLabelFont(fnt);
}

void Graph3D::setXAxisLabelFont(const QStringList &lst)
{
    if (lst.size() < 5)
        return;
    QFont fnt = normalizePlot3DFont(QFont(lst[1], lst[2].toInt(), lst[3].toInt(), lst[4].toInt()));
    sp->coordinates()->axes[X1].setLabelFont(fnt);
    sp->coordinates()->axes[X2].setLabelFont(fnt);
    sp->coordinates()->axes[X3].setLabelFont(fnt);
    sp->coordinates()->axes[X4].setLabelFont(fnt);
}

void Graph3D::setYAxisLabelFont(const QStringList &lst)
{
    if (lst.size() < 5)
        return;
    QFont fnt = normalizePlot3DFont(QFont(lst[1], lst[2].toInt(), lst[3].toInt(), lst[4].toInt()));
    sp->coordinates()->axes[Y1].setLabelFont(fnt);
    sp->coordinates()->axes[Y2].setLabelFont(fnt);
    sp->coordinates()->axes[Y3].setLabelFont(fnt);
    sp->coordinates()->axes[Y4].setLabelFont(fnt);
}

void Graph3D::setZAxisLabelFont(const QStringList &lst)
{
    if (lst.size() < 5)
        return;
    QFont fnt = normalizePlot3DFont(QFont(lst[1], lst[2].toInt(), lst[3].toInt(), lst[4].toInt()));
    sp->coordinates()->axes[Z1].setLabelFont(fnt);
    sp->coordinates()->axes[Z2].setLabelFont(fnt);
    sp->coordinates()->axes[Z3].setLabelFont(fnt);
    sp->coordinates()->axes[Z4].setLabelFont(fnt);
}

QStringList Graph3D::axisTickLengths()
{
    QStringList lst;
    double majorl, minorl;

    sp->coordinates()->axes[X1].ticLength(majorl, minorl);
    lst << QString::number(majorl);
    lst << QString::number(minorl);

    sp->coordinates()->axes[Y1].ticLength(majorl, minorl);
    lst << QString::number(majorl);
    lst << QString::number(minorl);

    sp->coordinates()->axes[Z1].ticLength(majorl, minorl);
    lst << QString::number(majorl);
    lst << QString::number(minorl);

    return lst;
}

void Graph3D::setTickLengths(const QStringList &lst)
{
    double majorl, minorl;
    QStringList tick_length = lst;
    if (tick_length.size() > 6
        || (!tick_length.isEmpty()
            && tick_length.first().compare(QStringLiteral("tickLengths"), Qt::CaseInsensitive)
                    == 0))
        tick_length.removeFirst();

    if (tick_length.size() >= 2) {
        majorl = tick_length[0].toDouble();
        minorl = tick_length[1].toDouble();
        sp->coordinates()->axes[X1].setTicLength(majorl, minorl);
        sp->coordinates()->axes[X2].setTicLength(majorl, minorl);
        sp->coordinates()->axes[X3].setTicLength(majorl, minorl);
        sp->coordinates()->axes[X4].setTicLength(majorl, minorl);
    }

    if (tick_length.size() >= 4) {
        majorl = tick_length[2].toDouble();
        minorl = tick_length[3].toDouble();
        sp->coordinates()->axes[Y1].setTicLength(majorl, minorl);
        sp->coordinates()->axes[Y2].setTicLength(majorl, minorl);
        sp->coordinates()->axes[Y3].setTicLength(majorl, minorl);
        sp->coordinates()->axes[Y4].setTicLength(majorl, minorl);
    }

    if (tick_length.size() >= 6) {
        majorl = tick_length[4].toDouble();
        minorl = tick_length[5].toDouble();
        sp->coordinates()->axes[Z1].setTicLength(majorl, minorl);
        sp->coordinates()->axes[Z2].setTicLength(majorl, minorl);
        sp->coordinates()->axes[Z3].setTicLength(majorl, minorl);
        sp->coordinates()->axes[Z4].setTicLength(majorl, minorl);
    }
}

void Graph3D::updateTickLength(int axis, double majorLength, double minorLength)
{
    double majorl, minorl;
    switch (axis) {
    case 0:
        sp->coordinates()->axes[X1].ticLength(majorl, minorl);
        if (majorl != majorLength || minorl != minorLength) {
            sp->coordinates()->axes[X1].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[X2].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[X3].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[X4].setTicLength(majorLength, minorLength);
        }
        break;

    case 1:
        sp->coordinates()->axes[Y1].ticLength(majorl, minorl);
        if (majorl != majorLength || minorl != minorLength) {
            sp->coordinates()->axes[Y1].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[Y2].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[Y3].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[Y4].setTicLength(majorLength, minorLength);
        }
        break;

    case 2:
        sp->coordinates()->axes[Z1].ticLength(majorl, minorl);
        if (majorl != majorLength || minorl != minorLength) {
            sp->coordinates()->axes[Z1].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[Z2].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[Z3].setTicLength(majorLength, minorLength);
            sp->coordinates()->axes[Z4].setTicLength(majorLength, minorLength);
        }
        break;
    }
    sp->update();
}

void Graph3D::rotationChanged(double, double, double)
{
    scheduleLiveFallbackRefresh();
    emit modified();
}

void Graph3D::scaleChanged(double, double, double)
{
    scheduleLiveFallbackRefresh();
    emit modified();
}

void Graph3D::shiftChanged(double, double, double)
{
    scheduleLiveFallbackRefresh();
    emit modified();
}

void Graph3D::zoomChanged(double)
{
    scheduleLiveFallbackRefresh();
    emit modified();
}

void Graph3D::resetAxesLabels()
{
    const QString lx = labels.value(0);
    sp->coordinates()->axes[X1].setLabelString(lx);
    sp->coordinates()->axes[X2].setLabelString(lx);
    sp->coordinates()->axes[X3].setLabelString(lx);
    sp->coordinates()->axes[X4].setLabelString(lx);

    const QString ly = labels.value(1);
    sp->coordinates()->axes[Y1].setLabelString(ly);
    sp->coordinates()->axes[Y2].setLabelString(ly);
    sp->coordinates()->axes[Y3].setLabelString(ly);
    sp->coordinates()->axes[Y4].setLabelString(ly);

    const QString lz = labels.value(2);
    sp->coordinates()->axes[Z1].setLabelString(lz);
    sp->coordinates()->axes[Z2].setLabelString(lz);
    sp->coordinates()->axes[Z3].setLabelString(lz);
    sp->coordinates()->axes[Z4].setLabelString(lz);
}

void Graph3D::setAxesLabels(const QStringList &l)
{
    while (labels.size() < 3)
        labels << QString();
    if (l.isEmpty())
        return;

    QStringList updated = labels;
    if (l.size() >= 1)
        updated[0] = l.at(0);
    if (l.size() >= 2)
        updated[1] = l.at(1);
    if (l.size() >= 3)
        updated[2] = l.at(2);

    sp->coordinates()->axes[X1].setLabelString(updated[0]);
    sp->coordinates()->axes[X2].setLabelString(updated[0]);
    sp->coordinates()->axes[X3].setLabelString(updated[0]);
    sp->coordinates()->axes[X4].setLabelString(updated[0]);

    sp->coordinates()->axes[Y1].setLabelString(updated[1]);
    sp->coordinates()->axes[Y2].setLabelString(updated[1]);
    sp->coordinates()->axes[Y3].setLabelString(updated[1]);
    sp->coordinates()->axes[Y4].setLabelString(updated[1]);

    sp->coordinates()->axes[Z1].setLabelString(updated[2]);
    sp->coordinates()->axes[Z2].setLabelString(updated[2]);
    sp->coordinates()->axes[Z3].setLabelString(updated[2]);
    sp->coordinates()->axes[Z4].setLabelString(updated[2]);

    labels = updated;
}

void Graph3D::updateLabel(int axis, const QString &label, const QFont &font)
{
    while (labels.size() < 3)
        labels << QString();
    const QFont f = normalizePlot3DFont(font);
    switch (axis) {
    case 0:
        if (labels[0] != label) {
            sp->coordinates()->axes[X1].setLabelString(label);
            sp->coordinates()->axes[X2].setLabelString(label);
            sp->coordinates()->axes[X3].setLabelString(label);
            sp->coordinates()->axes[X4].setLabelString(label);
            labels[0] = label;
        }
        if (sp->coordinates()->axes[X1].labelFont() != f) {
            sp->coordinates()->axes[X1].setLabelFont(f);
            sp->coordinates()->axes[X2].setLabelFont(f);
            sp->coordinates()->axes[X3].setLabelFont(f);
            sp->coordinates()->axes[X4].setLabelFont(f);
        }
        break;

    case 1:
        if (labels[1] != label) {
            sp->coordinates()->axes[Y1].setLabelString(label);
            sp->coordinates()->axes[Y2].setLabelString(label);
            sp->coordinates()->axes[Y3].setLabelString(label);
            sp->coordinates()->axes[Y4].setLabelString(label);

            labels[1] = label;
        }
        if (sp->coordinates()->axes[Y1].labelFont() != f) {
            sp->coordinates()->axes[Y1].setLabelFont(f);
            sp->coordinates()->axes[Y2].setLabelFont(f);
            sp->coordinates()->axes[Y3].setLabelFont(f);
            sp->coordinates()->axes[Y4].setLabelFont(f);
        }
        break;

    case 2:
        if (labels[2] != label) {
            sp->coordinates()->axes[Z1].setLabelString(label);
            sp->coordinates()->axes[Z2].setLabelString(label);
            sp->coordinates()->axes[Z3].setLabelString(label);
            sp->coordinates()->axes[Z4].setLabelString(label);
            labels[2] = label;
        }
        if (sp->coordinates()->axes[Z1].labelFont() != f) {
            sp->coordinates()->axes[Z1].setLabelFont(f);
            sp->coordinates()->axes[Z2].setLabelFont(f);
            sp->coordinates()->axes[Z3].setLabelFont(f);
            sp->coordinates()->axes[Z4].setLabelFont(f);
        }
        break;
    }

    sp->makeCurrent();
    sp->update();
    emit modified();
}

QFont Graph3D::xAxisLabelFont()
{
    return sp->coordinates()->axes[X1].labelFont();
}

QFont Graph3D::yAxisLabelFont()
{
    return sp->coordinates()->axes[Y1].labelFont();
}

QFont Graph3D::zAxisLabelFont()
{
    return sp->coordinates()->axes[Z1].labelFont();
}

double Graph3D::xStart()
{
    double start, stop;
    sp->coordinates()->axes[X1].limits(start, stop);
    return start;
}

double Graph3D::xStop()
{
    double start, stop;
    sp->coordinates()->axes[X1].limits(start, stop);
    return stop;
}

double Graph3D::yStart()
{
    double start, stop;
    sp->coordinates()->axes[Y1].limits(start, stop);
    return start;
}

double Graph3D::yStop()
{
    double start, stop;
    sp->coordinates()->axes[Y1].limits(start, stop);
    return stop;
}

double Graph3D::zStart()
{
    double start, stop;
    sp->coordinates()->axes[Z1].limits(start, stop);
    return start;
}

double Graph3D::zStop()
{
    double start, stop;
    sp->coordinates()->axes[Z1].limits(start, stop);
    return stop;
}

QStringList Graph3D::scaleLimits()
{
    QStringList limits;
    double start, stop;
    int majors, minors;

    sp->coordinates()->axes[X1].limits(start, stop);
    majors = sp->coordinates()->axes[X1].majors();
    minors = sp->coordinates()->axes[X1].minors();

    limits << QString::number(start, 'g', QLocale::FloatingPointShortest);
    limits << QString::number(stop, 'g', QLocale::FloatingPointShortest);
    limits << QString::number(majors);
    limits << QString::number(minors);
    limits << QString::number(scaleType[0]);

    sp->coordinates()->axes[Y1].limits(start, stop);
    majors = sp->coordinates()->axes[Y1].majors();
    minors = sp->coordinates()->axes[Y1].minors();

    limits << QString::number(start, 'g', QLocale::FloatingPointShortest);
    limits << QString::number(stop, 'g', QLocale::FloatingPointShortest);
    limits << QString::number(majors);
    limits << QString::number(minors);
    limits << QString::number(scaleType[1]);

    sp->coordinates()->axes[Z1].limits(start, stop);
    majors = sp->coordinates()->axes[Z1].majors();
    minors = sp->coordinates()->axes[Z1].minors();

    limits << QString::number(start, 'g', QLocale::FloatingPointShortest);
    limits << QString::number(stop, 'g', QLocale::FloatingPointShortest);
    limits << QString::number(majors);
    limits << QString::number(minors);
    limits << QString::number(scaleType[2]);

    return limits;
}

QStringList Graph3D::scaleTicks()
{
    QStringList limits;
    int majors, minors;

    majors = sp->coordinates()->axes[X1].majors();
    minors = sp->coordinates()->axes[X1].minors();
    limits << QString::number(majors);
    limits << QString::number(minors);

    majors = sp->coordinates()->axes[Y1].majors();
    minors = sp->coordinates()->axes[Y1].minors();
    limits << QString::number(majors);
    limits << QString::number(minors);

    majors = sp->coordinates()->axes[Z1].majors();
    minors = sp->coordinates()->axes[Z1].minors();
    limits << QString::number(majors);
    limits << QString::number(minors);

    return limits;
}

void Graph3D::updateScale(int axis, const QStringList &options)
{
    if (options.size() < 5)
        return;

    double xMin, xMax, yMin, yMax, zMin, zMax;
    double *min, *max;
    int majors, minors, newMaj, newMin;
    Qwt3D::Axis *targetAxes[4];

    sp->makeCurrent();

    switch (axis) {
    case 0:
        targetAxes[0] = &sp->coordinates()->axes[X1];
        targetAxes[1] = &sp->coordinates()->axes[X2];
        targetAxes[2] = &sp->coordinates()->axes[X3];
        targetAxes[3] = &sp->coordinates()->axes[X4];
        min = &xMin;
        max = &xMax;
        break;
    case 1:
        targetAxes[0] = &sp->coordinates()->axes[Y1];
        targetAxes[1] = &sp->coordinates()->axes[Y2];
        targetAxes[2] = &sp->coordinates()->axes[Y3];
        targetAxes[3] = &sp->coordinates()->axes[Y4];
        min = &yMin;
        max = &yMax;
        break;
    case 2:
        targetAxes[0] = &sp->coordinates()->axes[Z1];
        targetAxes[1] = &sp->coordinates()->axes[Z2];
        targetAxes[2] = &sp->coordinates()->axes[Z3];
        targetAxes[3] = &sp->coordinates()->axes[Z4];
        min = &zMin;
        max = &zMax;
        break;
    default:
        throw runtime_error("invalid axis");
    }

    majors = targetAxes[0]->majors();
    minors = targetAxes[0]->minors();

    sp->coordinates()->axes[X1].limits(xMin, xMax);
    sp->coordinates()->axes[Y1].limits(yMin, yMax);
    sp->coordinates()->axes[Z1].limits(zMin, zMax);

    const bool automatic = options[0].isEmpty() && options[1].isEmpty();
    if (automatic)
        setAutoRange(axis);
    const bool limitsChanged = !automatic
            && (*min != options[0].toDouble() || *max != options[1].toDouble());
    if (limitsChanged) {
        *min = options[0].toDouble();
        *max = options[1].toDouble();
        updateScales(xMin, xMax, yMin, yMax, zMin, zMax);
        sp->legend()->setLimits(zMin, zMax);
        setUserRange(axis);
    }

    if (scaleType.size() < 3)
        scaleType.resize(3);
    const int newScaleType = (options[4] == "0") ? 0 : 1;
    const bool scaleTypeChanged = (scaleType[axis] != newScaleType);
    double autoFrom = 0.0, autoTo = 0.0;
    autoZRange(autoFrom, autoTo);
    scaleType[axis] = newScaleType;
    if (scaleTypeChanged) {
        const BoxLayout layout = boxLayout();
        if (followAutoZRange(autoFrom, autoTo)) // the range of bars has 0 only on a linear axis
            setBoxLayout(layout);
        const Qwt3D::SCALETYPE qwtSt = (newScaleType == 0) ? LINEARSCALE : LOG10SCALE;
        for (int i = 0; i < 4; ++i)
            targetAxes[i]->setScale(qwtSt);
        if (axis == 2)
            sp->legend()->setScale(qwtSt);
    }

    newMaj = options[2].toInt();
    if (majors != newMaj)
        for (int i = 0; i < 4; i++)
            targetAxes[i]->setMajors(newMaj);

    newMin = options[3].toInt();
    if (minors != newMin)
        for (int i = 0; i < 4; i++)
            targetAxes[i]->setMinors(newMin);

    update();
    emit modified();
}

void Graph3D::updateScales(double xl, double xr, double yl, double yr, double zl, double zr)
{
    const bool nonInteractive = isGraph3DNonInteractive(this);
    if (!nonInteractive)
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    // The box keeps its shape and size in the picture, whatever the new ranges are.
    const BoxLayout layout = boxLayout();
    loadInRanges(xl, xr, yl, yr, zl, zr);
    setBoxLayout(layout);

    if (!nonInteractive)
        QApplication::restoreOverrideCursor();
}

void Graph3D::loadInRanges(double xl, double xr, double yl, double yr, double zl, double zr)
{
    if (func) {
        func->setDomain(xl, xr, yl, yr);
        func->setMinZ(zl);
        func->setMaxZ(zr);
        func->create();
        sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
        sp->legend()->setLimits(zl, zr);
        sp->legend()->setMajors(legendMajorTicks);
        update();
    } else if (d_matrix) {
        updateScalesFromMatrix(xl, xr, yl, yr, zl, zr);
    } else if (worksheet) {
        int xCol = -1, yCol = -1, zCol = -1;
        bool isXYZ = false;
        if (parsePlotAssociationColumns(worksheet.data(), plotAssociation, xCol, yCol, zCol, isXYZ)) {
            if (isXYZ) {
                updateScales(xl, xr, yl, yr, zl, zr, xCol, yCol, zCol);
                sp->legend()->setLimits(zl, zr);
                sp->legend()->setMajors(legendMajorTicks);
                update();
            } else {
                updateScales(xl, xr, yl, yr, zl, zr, xCol, yCol);
                sp->legend()->setLimits(zl, zr);
                sp->legend()->setMajors(legendMajorTicks);
                update();
            }
        }
    } else {
        sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
        sp->legend()->setLimits(zl, zr);
        sp->legend()->setMajors(legendMajorTicks);
        update();
    }
}

void Graph3D::autoZRange(double &from, double &to) const
{
    from = sp->hull().minVertex.z;
    to = sp->hull().maxVertex.z;
    if (pointStyle == VerticalBars && scaleType.value(2) == 0) { // the height of a bar is its value
        from = qMin(from, 0.0);
        to = qMax(to, 0.0);
    }
    widenFlatRange(from, to);
}

bool Graph3D::followAutoZRange(double from, double to)
{
    if (func || d_userRange[2].set)
        return false;
    double zl = 0.0, zr = 0.0, newFrom = 0.0, newTo = 0.0;
    sp->coordinates()->axes[Z1].limits(zl, zr);
    autoZRange(newFrom, newTo);
    const double eps = 1e-9 * qMax(std::fabs(zr - zl), std::fabs(newTo - newFrom));
    if (!std::isfinite(newTo - newFrom) || !(std::fabs(zl - from) <= eps)
        || !(std::fabs(zr - to) <= eps)
        || (std::fabs(zl - newFrom) <= eps && std::fabs(zr - newTo) <= eps))
        return false;
    const Triple lo = sp->box().minVertex, hi = sp->box().maxVertex;
    sp->makeCurrent();
    sp->createCoordinateSystem(Triple(lo.x, lo.y, newFrom), Triple(hi.x, hi.y, newTo));
    sp->legend()->setLimits(newFrom, newTo);
    sp->legend()->setMajors(legendMajorTicks);
    return true;
}

void Graph3D::setPointStyle(PointStyle style)
{
    double from = 0.0, to = 0.0;
    autoZRange(from, to);
    pointStyle = style;
    const BoxLayout layout = boxLayout();
    if (followAutoZRange(from, to))
        setBoxLayout(layout);
}

void Graph3D::setUserRange(int axis)
{
    static const int kAxes[3] = { X1, Y1, Z1 };
    if (axis < 0 || axis > 2 || func)
        return;
    UserRange &r = d_userRange[axis];
    r.set = true;
    sp->coordinates()->axes[kAxes[axis]].limits(r.from, r.to);
}

void Graph3D::setAutoRange(int axis)
{
    if (axis < 0 || axis > 2 || func)
        return;
    d_userRange[axis].set = false;
    const BoxLayout layout = boxLayout(); // as for any other new range
    int xCol = -1, yCol = -1, zCol = -1;
    bool isXYZ = false;
    if (d_matrix) {
        updateMatrixData(d_matrix);
    } else if (axis == 1 && worksheet
               && parsePlotAssociationColumns(worksheet, plotAssociation, xCol, yCol, zCol, isXYZ)
               && !isXYZ) { // the width of a ribbon is made when the data are added
        const UserRange x = d_userRange[0], z = d_userRange[2];
        addData(worksheet, xCol, yCol);
        d_userRange[0] = x;
        d_userRange[2] = z;
        updateData(worksheet);
    } else if (worksheet) {
        updateData(worksheet);
    }
    setBoxLayout(layout);
}

void Graph3D::setUserRanges(const QStringList &flags)
{
    for (int axis = 0; axis < 3; ++axis)
        if (flags.value(axis + 1).toInt() != 0)
            setUserRange(axis);
}

QVector<double> Graph3D::relativeTickLengths() const
{
    static const int kAxes[3] = { X1, Y1, Z1 };
    const Triple span = sp->coordinates()->second() - sp->coordinates()->first();
    QVector<double> l;
    for (int i = 0; i < 3; ++i) { // the ticks of X point along Y, those of Y and Z along X
        const double along = std::fabs(i == 0 ? span.y : span.x);
        double major = 0.0, minor = 0.0;
        sp->coordinates()->axes[kAxes[i]].ticLength(major, minor);
        l << (along > 0.0 ? major / along : 0.1) << (along > 0.0 ? minor / along : 0.06);
    }
    return l;
}

void Graph3D::finishDataUpdate(const QVector<double> &ticksBefore)
{
    if (sp->plotStyle() == NOPLOT)
        return; // nothing to draw: the axes are as they were

    double zFrom = 0.0, zTo = 0.0;
    sp->coordinates()->axes[Z1].limits(zFrom, zTo);
    followAutoZRange(zFrom, zTo); // still the range of the data
    if (d_userRange[0].set || d_userRange[1].set || d_userRange[2].set) {
        static const int kAxes[3] = { X1, Y1, Z1 };
        double from[3], to[3];
        for (int i = 0; i < 3; ++i) {
            sp->coordinates()->axes[kAxes[i]].limits(from[i], to[i]);
            if (d_userRange[i].set) {
                from[i] = d_userRange[i].from;
                to[i] = d_userRange[i].to;
            }
        }
        loadInRanges(from[0], to[0], from[1], to[1], from[2], to[2]);
    }
    if (d_autoscale)
        findBestLayout();

    // New ranges and the best layout have ticks of 0.1 and 0.06 of the box; others are the user's.
    const Triple span = sp->coordinates()->second() - sp->coordinates()->first();
    for (int i = 0; i < 3; ++i) {
        const double major = ticksBefore[2 * i], minor = ticksBefore[2 * i + 1];
        if (d_autoscale && std::fabs(major - 0.1) < 1e-6 && std::fabs(minor - 0.06) < 1e-6)
            continue;
        const double along = std::fabs(i == 0 ? span.y : span.x);
        if (along > 0.0 && std::isfinite(along))
            updateTickLength(i, major * along, minor * along);
    }
}

void Graph3D::updateScalesFromMatrix(double xl, double xr, double yl, double yr, double zl,
                                     double zr)
{
    if (!d_matrix || d_matrix->numCols() <= 0 || d_matrix->numRows() <= 0
        || !std::isfinite(xl) || !std::isfinite(xr) || !std::isfinite(yl)
        || !std::isfinite(yr) || !std::isfinite(zl) || !std::isfinite(zr)) {
        return;
    }

    const int mCols = d_matrix->numCols();
    const int mRows = d_matrix->numRows();

    // A surface needs two rows and two columns (qwtplot3d spaces the grid by range / (n - 1)).
    if (mCols < 2 || mRows < 2) {
        sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
        sp->legend()->setLimits(zl, zr);
        update();
        return;
    }

    // The whole matrix at its own positions: what is outside the axis ranges is cut off when it is
    // drawn. loadFromData() takes data[x index][y index]: x runs along the matrix columns.
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
    double **data_matrix = Matrix::allocateMatrixData(mCols, mRows);
    for (int c = 0; c < mCols; c++) {
        for (int r = 0; r < mRows; r++) {
            const double v = d_matrix->cell(r, c);
            data_matrix[c][r] = std::isfinite(v) ? v : kNaN;
        }
    }
    sp->makeCurrent();
    resetNonEmptyStyle();
    sp->loadFromData(data_matrix, mCols, mRows, d_matrix->xStart(), d_matrix->xEnd(),
                     d_matrix->yStart(), d_matrix->yEnd());
    Matrix::freeMatrixData(data_matrix, mCols);

    sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
    sp->legend()->setLimits(zl, zr);
    sp->legend()->setMajors(legendMajorTicks);
    update();
}

void Graph3D::updateScales(double xl, double xr, double yl, double yr, double zl, double zr,
                           int xcol, int ycol)
{
    if (!worksheet)
        return;
    Column *xColPtr = worksheet->column(xcol);
    Column *yColPtr = worksheet->column(ycol);
    if (!xColPtr || !yColPtr)
        return;

    int r = worksheet->numRows();
    int i, xmesh = 0;
    double xv, yv;

    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !xColPtr->isMasked(i)
            && !yColPtr->isMasked(i)) {
            xv = worksheet->cell(i, xcol);
            yv = worksheet->cell(i, ycol);
            if (std::isfinite(xv) && std::isfinite(yv) && xv >= xl && xv <= xr)
                xmesh++;
        }
    }

    // Fewer than two points in the X range: empty plot instead of NaN vertices (see
    // addData(Table *, const QString &, const QString &, double, ...)); a wider range draws again.
    if (xmesh < 2) {
        sp->makeCurrent();
        sp->setPlotStyle(NOPLOT);
        sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
        return;
    }

    sp->makeCurrent();
    resetNonEmptyStyle();
    loadTableRows(worksheet, xcol, -1, ycol, yl, yr);
    sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
}

void Graph3D::updateScales(double xl, double xr, double yl, double yr, double zl, double zr,
                           int xCol, int yCol, int zCol)
{
    if (!worksheet)
        return;
    Column *xColPtr = worksheet->column(xCol);
    Column *yColPtr = worksheet->column(yCol);
    Column *zColPtr = worksheet->column(zCol);
    if (!xColPtr || !yColPtr || !zColPtr)
        return;

    int r = worksheet->numRows();
    int i, columns = 0;
    double xv, yv, zv;
    for (i = 0; i < r; i++) {
        if (!xColPtr->isInvalid(i) && !yColPtr->isInvalid(i) && !zColPtr->isInvalid(i)
            && !xColPtr->isMasked(i) && !yColPtr->isMasked(i) && !zColPtr->isMasked(i)) {
            xv = worksheet->cell(i, xCol);
            yv = worksheet->cell(i, yCol);
            zv = worksheet->cell(i, zCol);
            if (std::isfinite(xv) && std::isfinite(yv) && std::isfinite(zv) && xv >= xl && xv <= xr
                && yv >= yl && yv <= yr)
                columns++;
        }
    }

    if (columns == 0) {
        sp->makeCurrent();
        sp->setPlotStyle(NOPLOT);
        sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
        return;
    }

    sp->makeCurrent();
    resetNonEmptyStyle();
    loadTableRows(worksheet, xCol, yCol, zCol);
    sp->createCoordinateSystem(Triple(xl, yl, zl), Triple(xr, yr, zr));
}

void Graph3D::setTicks(const QStringList &options)
{
    if (options.isEmpty())
        return;
    int off = 0;
    if (options.size() == 6) {
        off = 0;
    } else if (options.size() >= 7
               || options.first().compare(QStringLiteral("tics"), Qt::CaseInsensitive) == 0) {
        off = 1;
    } else {
        return;
    }

    int min, maj;
    if (off + 0 < options.size()) {
        maj = options[off + 0].toInt();
        sp->coordinates()->axes[X1].setMajors(maj);
        sp->coordinates()->axes[X2].setMajors(maj);
        sp->coordinates()->axes[X3].setMajors(maj);
        sp->coordinates()->axes[X4].setMajors(maj);
    }
    if (off + 1 < options.size()) {
        min = options[off + 1].toInt();
        sp->coordinates()->axes[X1].setMinors(min);
        sp->coordinates()->axes[X2].setMinors(min);
        sp->coordinates()->axes[X3].setMinors(min);
        sp->coordinates()->axes[X4].setMinors(min);
    }
    if (off + 2 < options.size()) {
        maj = options[off + 2].toInt();
        sp->coordinates()->axes[Y1].setMajors(maj);
        sp->coordinates()->axes[Y2].setMajors(maj);
        sp->coordinates()->axes[Y3].setMajors(maj);
        sp->coordinates()->axes[Y4].setMajors(maj);
    }
    if (off + 3 < options.size()) {
        min = options[off + 3].toInt();
        sp->coordinates()->axes[Y1].setMinors(min);
        sp->coordinates()->axes[Y2].setMinors(min);
        sp->coordinates()->axes[Y3].setMinors(min);
        sp->coordinates()->axes[Y4].setMinors(min);
    }
    if (off + 4 < options.size()) {
        maj = options[off + 4].toInt();
        sp->coordinates()->axes[Z1].setMajors(maj);
        sp->coordinates()->axes[Z2].setMajors(maj);
        sp->coordinates()->axes[Z3].setMajors(maj);
        sp->coordinates()->axes[Z4].setMajors(maj);
    }
    if (off + 5 < options.size()) {
        min = options[off + 5].toInt();
        sp->coordinates()->axes[Z1].setMinors(min);
        sp->coordinates()->axes[Z2].setMinors(min);
        sp->coordinates()->axes[Z3].setMinors(min);
        sp->coordinates()->axes[Z4].setMinors(min);
    }
}

void Graph3D::setScaleTypes(const QStringList &types)
{
    if (!sp || types.isEmpty())
        return;

    int offset = 0;
    if (types.first().compare(QStringLiteral("ScaleTypes"), Qt::CaseInsensitive) == 0
        || types.size() >= 4) {
        offset = 1;
    }

    if (scaleType.size() < 3)
        scaleType.resize(3);

    static const int kAxisEdges[3][4] = {
        { X1, X2, X3, X4 },
        { Y1, Y2, Y3, Y4 },
        { Z1, Z2, Z3, Z4 }
    };
    for (int axis = 0; axis < 3; ++axis) {
        if (offset + axis >= types.size())
            break;
        const int st = (types.at(offset + axis).toInt() != 0) ? 1 : 0;
        scaleType[axis] = st;
        const int savedMaj = sp->coordinates()->axes[kAxisEdges[axis][0]].majors();
        const int savedMin = sp->coordinates()->axes[kAxisEdges[axis][0]].minors();
        const Qwt3D::SCALETYPE qwtSt = (st == 0) ? LINEARSCALE : LOG10SCALE;
        for (int i = 0; i < 4; ++i) {
            sp->coordinates()->axes[kAxisEdges[axis][i]].setScale(qwtSt);
            sp->coordinates()->axes[kAxisEdges[axis][i]].setMajors(savedMaj);
            sp->coordinates()->axes[kAxisEdges[axis][i]].setMinors(savedMin);
        }
        if (axis == 2)
            sp->legend()->setScale(qwtSt);
    }
}

void Graph3D::setColors(const QColor &meshColor, const QColor &axesColor, const QColor &numColor,
                        const QColor &labelColor, const QColor &bgColor, const QColor &gridColor)
{
    if (meshCol != meshColor) {
        sp->setMeshColor(Qt2GL(meshColor));
        meshCol = meshColor;
    }

    if (axesCol != axesColor) {
        sp->coordinates()->setAxesColor(Qt2GL(axesColor));
        axesCol = axesColor;
    }

    if (numCol != numColor) {
        sp->coordinates()->setNumberColor(Qt2GL(numColor));
        numCol = numColor;
    }

    if (labelsCol != labelColor) {
        sp->coordinates()->setLabelColor(Qt2GL(labelColor));
        labelsCol = labelColor;
    }

    if (bgCol != bgColor) {
        sp->setBackgroundColor(Qt2GL(bgColor));
        bgCol = bgColor;
    }

    if (gridCol != gridColor) {
        sp->coordinates()->setGridLinesColor(Qt2GL(gridColor));
        gridCol = gridColor;
    }
}

void Graph3D::setColors(const QStringList &colors)
{
    if (colors.size() > 1) {
        meshCol = QColor(COLORVALUE(colors[1]));
        sp->setMeshColor(Qt2GL(meshCol));
    }
    if (colors.size() > 2) {
        axesCol = QColor(COLORVALUE(colors[2]));
        sp->coordinates()->setAxesColor(Qt2GL(axesCol));
    }
    if (colors.size() > 3) {
        numCol = QColor(COLORVALUE(colors[3]));
        sp->coordinates()->setNumberColor(Qt2GL(numCol));
    }
    if (colors.size() > 4) {
        labelsCol = QColor(COLORVALUE(colors[4]));
        sp->coordinates()->setLabelColor(Qt2GL(labelsCol));
    }
    if (colors.size() > 5) {
        bgCol = QColor(COLORVALUE(colors[5]));
        sp->setBackgroundColor(Qt2GL(bgCol));
    }
    if (colors.size() > 6) {
        gridCol = QColor(COLORVALUE(colors[6]));
        sp->coordinates()->setGridLinesColor(Qt2GL(gridCol));
    }

    if (colors.size() > 9) {
        QColor min = QColor(COLORVALUE(colors[7]));
        QColor max = QColor(COLORVALUE(colors[8]));
        const double newAlpha = qBound(0.0, colors[9].toDouble(), 1.0);
        alpha = newAlpha;
        if (colors.size() >= 11 && !colors[10].isEmpty()) {
            fromColor = min;
            toColor = max;
            d_applied_alpha = -1.0;
            setDataColorMap(colors[10]);
            if (d_applied_alpha != alpha)
                setDataColors(min, max);
        } else if (min == fromColor && max == toColor && color_map.isEmpty() && col_ == nullptr) {
            if (sp && sp->dataColor() && d_applied_alpha != alpha) {
                if (auto *sc = dynamic_cast<StandardColor *>(const_cast<Color *>(sp->dataColor())))
                    sc->setAlpha(alpha);
                d_applied_alpha = alpha;
                if (legendOn)
                    sp->showColorLegend(true);
            }
        } else {
            d_applied_alpha = -1.0; // force color table rebuild with restored alpha
            setDataColors(min, max);
        }
    } else if (colors.size() > 8) {
        QColor min = QColor(COLORVALUE(colors[7]));
        QColor max = QColor(COLORVALUE(colors[8]));
        if (min != fromColor || max != toColor || !color_map.isEmpty()) {
            d_applied_alpha = -1.0;
            setDataColors(min, max);
        }
    }
}

void Graph3D::updateColors(const QColor &meshColor, const QColor &axesColor, const QColor &numColor,
                           const QColor &labelColor, const QColor &bgColor, const QColor &gridColor)
{
    if (meshCol != meshColor) {
        sp->setMeshColor(Qt2GL(meshColor));
        meshCol = meshColor;
    }

    if (axesCol != axesColor) {
        sp->coordinates()->setAxesColor(Qt2GL(axesColor));
        axesCol = axesColor;
    }

    if (numCol != numColor) {
        sp->coordinates()->setNumberColor(Qt2GL(numColor));
        numCol = numColor;
    }

    if (labelsCol != labelColor) {
        sp->coordinates()->setLabelColor(Qt2GL(labelColor));
        labelsCol = labelColor;
    }

    if (bgCol != bgColor) {
        sp->setBackgroundColor(Qt2GL(bgColor));
        bgCol = bgColor;
    }

    if (gridCol != gridColor) {
        sp->coordinates()->setGridLinesColor(Qt2GL(gridColor));
        gridCol = gridColor;
    }

    sp->updateData();
    sp->update();
    emit modified();
}

void Graph3D::scaleFonts(double factor)
{
    if (!std::isfinite(factor) || factor <= 0.0)
        return;
    const double clampedFactor = std::clamp(factor, 0.25, 16.0);
    auto scaleFont = [clampedFactor](QFont f) {
        if (f.pointSizeF() > 0.0) {
            f.setPointSizeF(std::clamp(f.pointSizeF() * clampedFactor, 1.0, 256.0));
        } else if (f.pixelSize() > 0) {
            f.setPixelSize(std::clamp(qRound(f.pixelSize() * clampedFactor), 1, 512));
        }
        return f;
    };

    QFont font = scaleFont(sp->coordinates()->axes[X1].numberFont());
    sp->coordinates()->setNumberFont(font);
    sp->legend()->setNumberFont(font);

    titleFnt = scaleFont(titleFnt);
    const int titlePt = (titleFnt.pointSize() > 0)
            ? titleFnt.pointSize()
            : std::max(1, qRound(titleFnt.pixelSize() * 0.75));
    sp->setTitleFont(titleFnt.family(), titlePt, titleFnt.weight(), titleFnt.italic());

    setXAxisLabelFont(scaleFont(xAxisLabelFont()));
    setYAxisLabelFont(scaleFont(yAxisLabelFont()));
    setZAxisLabelFont(scaleFont(zAxisLabelFont()));
}

void Graph3D::resizeEvent(QResizeEvent *e)
{
    QMdiSubWindow::resizeEvent(e);
    const QSize targetSz = (widget() && widget()->width() > 0 && widget()->height() > 0)
            ? widget()->size()
            : e->size();
    if (sp) {
        if (sp->context() && sp->isValid())
            sp->makeCurrent();
        sp->resize(targetSz);
    }
    if (d_fallback_overlay && sp)
        d_fallback_overlay->setGeometry(sp->geometry());

    if (!ignoreFonts && this->isVisible() && e->oldSize().height() > 0 && e->size().height() > 0) {
        double ratio = (double)e->size().height() / (double)e->oldSize().height();
        if (std::isfinite(ratio) && ratio > 0.0)
            scaleFonts(std::clamp(ratio, 0.25, 4.0));
    }

    if (sp)
        sp->update();
    scheduleLiveFallbackRefresh();
    emit resizedWindow(this);
    emit modified();
}

void Graph3D::contextMenuEvent(QContextMenuEvent *e)
{
    if (d_suppress_next_context_menu) {
        d_suppress_next_context_menu = false;
        e->accept();
        return;
    }
    if (widget()->geometry().contains(e->pos())) {
        emit showContextMenu();
    } else {
        emit showTitleBarMenu();
    }
    e->accept();
}

void Graph3D::setFramed()
{
    if (sp->coordinates()->style() == FRAME)
        return;

    sp->makeCurrent();
    sp->setCoordinateStyle(FRAME);
}

void Graph3D::setBoxed()
{
    if (sp->coordinates()->style() == BOX)
        return;

    sp->makeCurrent();
    sp->setCoordinateStyle(BOX);
}

void Graph3D::setNoAxes()
{
    if (sp->coordinates()->style() == NOCOORD)
        return;

    sp->makeCurrent();
    sp->setCoordinateStyle(NOCOORD);
}

void Graph3D::setNoGrid()
{
    if (sp->plotStyle() == FILLED)
        return;

    sp->makeCurrent();
    sp->setPlotStyle(FILLED);
    sp->updateData();
    sp->update();

    style_ = FILLED;
    setPointStyle(None);
}

void Graph3D::setFilledMesh()
{
    if (sp->plotStyle() == FILLEDMESH)
        return;

    sp->makeCurrent();
    sp->setPlotStyle(FILLEDMESH);
    sp->updateData();
    sp->update();

    style_ = FILLEDMESH;
    setPointStyle(None);
}

void Graph3D::setHiddenLineGrid()
{
    if (sp->plotStyle() == HIDDENLINE)
        return;

    sp->makeCurrent();
    sp->setPlotStyle(HIDDENLINE);
    sp->showColorLegend(false);
    sp->updateData();
    sp->update();

    style_ = HIDDENLINE;
    setPointStyle(None);
    legendOn = false;
}

void Graph3D::setLineGrid()
{
    if (sp->plotStyle() == WIREFRAME)
        return;

    sp->makeCurrent();
    sp->setPlotStyle(WIREFRAME);
    sp->showColorLegend(false);
    sp->updateData();
    sp->update();

    setPointStyle(None);
    style_ = WIREFRAME;
    legendOn = false;
}

void Graph3D::setPointsMesh()
{
    if (!sp || pointStyle == Dots)
        return;

    setPointStyle(Dots);
    style_ = Qwt3D::USER;

    sp->makeCurrent();
    sp->setPlotStyle(Dot(pointSize, smooth));
    sp->updateData();
    sp->update();
}

void Graph3D::setConesMesh()
{
    if (!sp || pointStyle == Cones)
        return;

    const bool nonInteractive = isGraph3DNonInteractive(this);
    if (!nonInteractive)
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    setPointStyle(Cones);
    style_ = Qwt3D::USER;

    sp->makeCurrent();
    sp->setPlotStyle(Cone3D(conesRad, conesQuality));
    sp->updateData();
    sp->update();

    if (!nonInteractive)
        QApplication::restoreOverrideCursor();
}

void Graph3D::setCrossMesh()
{
    if (!sp || pointStyle == HairCross)
        return;

    setPointStyle(HairCross);
    style_ = Qwt3D::USER;

    sp->makeCurrent();
    sp->setPlotStyle(CrossHair(crossHairRad, crossHairLineWidth, crossHairSmooth, crossHairBoxed));
    sp->updateData();
    sp->update();
}

void Graph3D::clearData()
{
    d_matrix.clear();
    worksheet.clear();
    if (func) {
        delete func;
        func = nullptr;
    }
    plotAssociation = QString();

    sp->makeCurrent();
    sp->loadFromData(0, 0, 0, false, false);
    sp->updateData();
    sp->update();
}

bool Graph3D::restoreData(Table *table, Matrix *matrix, const QString &association)
{
    int xCol = -1, yCol = -1, zCol = -1;
    bool isXYZ = false;
    if (!matrix && !parsePlotAssociationColumns(table, association, xCol, yCol, zCol, isXYZ))
        return false;
    plotAssociation = association;
    d_matrix = matrix;
    worksheet = matrix ? nullptr : table;
    if (matrix)
        updateMatrixData(matrix);
    else
        updateData(table);
    return true;
}

void Graph3D::setBarsPlot()
{
    if (pointStyle == VerticalBars)
        return;

    const bool nonInteractive = isGraph3DNonInteractive(this);
    if (!nonInteractive)
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    setPointStyle(VerticalBars);
    style_ = Qwt3D::USER;

    sp->makeCurrent();
    sp->setPlotStyle(Bar(barsRad));
    sp->updateData();
    sp->update();

    if (!nonInteractive)
        QApplication::restoreOverrideCursor();
}

void Graph3D::setFloorData()
{
    if (sp->floorStyle() == FLOORDATA)
        return;

    sp->makeCurrent();
    sp->setFloorStyle(FLOORDATA);
    sp->updateData();
    sp->update();
}

void Graph3D::setFloorIsolines()
{
    if (sp->floorStyle() == FLOORISO)
        return;

    sp->makeCurrent();
    sp->setFloorStyle(FLOORISO);
    sp->updateData();
    sp->update();
}

void Graph3D::setEmptyFloor()
{
    if (sp->floorStyle() == NOFLOOR)
        return;

    sp->makeCurrent();
    sp->setFloorStyle(NOFLOOR);
    sp->updateData();
    sp->update();
}

void Graph3D::setMeshLineWidth(int lw)
{
    lw = std::clamp(lw, 0, 100); // Qwt3D asserts val >= 0; damaged projects carry any int
    if ((int)sp->meshLineWidth() == lw)
        return;

    sp->makeCurrent();
    sp->setMeshLineWidth((double)lw);
    sp->updateData();
    sp->update();
}

int Graph3D::grids()
{
    return sp->coordinates()->grids();
}

void Graph3D::setGrid(Qwt3D::SIDE s, bool b)
{
    if (!sp)
        return;

    int sum = sp->coordinates()->grids();

    if (b)
        sum |= s;
    else
        sum &= ~s;

    sp->coordinates()->setGridLines(sum != Qwt3D::NOSIDEGRID, false, sum);
    sp->update();
    emit modified();
}

void Graph3D::setGrid(int grids)
{
    if (!sp)
        return;

    sp->coordinates()->setGridLines(true, false, grids);
}

void Graph3D::setLeftGrid(bool b)
{
    setGrid(Qwt3D::LEFT, b);
}
void Graph3D::setRightGrid(bool b)
{
    setGrid(Qwt3D::RIGHT, b);
}
void Graph3D::setCeilGrid(bool b)
{
    setGrid(Qwt3D::CEIL, b);
}
void Graph3D::setFloorGrid(bool b)
{
    setGrid(Qwt3D::FLOOR, b);
}
void Graph3D::setFrontGrid(bool b)
{
    setGrid(Qwt3D::FRONT, b);
}
void Graph3D::setBackGrid(bool b)
{
    setGrid(Qwt3D::BACK, b);
}

void Graph3D::print()
{
    if (isGraph3DNonInteractive(this) || !sp)
        return;

    QPrinter printer;
    printer.setPageOrientation(QPageLayout::Landscape);
    printer.setColorMode(QPrinter::Color);
    printer.setFullPage(false);

    QPointer<Graph3D> self(this);
    SafeWidgetGuard<QPrintDialog> dlgGuard{ QPointer<QPrintDialog>(new QPrintDialog(&printer, this)) };
    if (!dlgGuard.ptr)
        return;
    if (dlgGuard.ptr->exec()) {
        if (!self || !dlgGuard.ptr)
            return;
        const QImage img = renderExportImage(96);
        if (!self)
            return;
        if (!img.isNull()) {
            QPainter paint(&printer);
            paint.drawImage(QPoint(0, 0), img);
            paint.end();
        } else if (!isGraph3DNonInteractive(this))
            SafeModal::critical(this, tr("IO Error"),
                                tr("Could not print: <h4>") + QString(name()) + "</h4>.");
    }
}

void Graph3D::copyImage()
{
    if (!sp)
        return;
    QImage fb = renderExportImage(300);
    if (fb.isNull())
        return;
#ifdef Q_OS_WIN
    if (SciDAVisOle::copyImageAsOle(qobject_cast<ApplicationWindow *>(window()), fb, name())) {
        sp->updateData();
        return;
    }
#endif
    QApplication::clipboard()->setPixmap(QPixmap::fromImage(fb), QClipboard::Clipboard);
    sp->updateData();
}

namespace {
void setGraph3DExportError(QString *errOut, const QString &msg)
{
    if (errOut)
        *errOut = msg;
}
} // namespace

void Graph3D::exportImage(const QString &fileName, int quality, bool transparent, int dpi)
{
    // Never let an exception escape to the Qt event loop; callers that need the result
    // should use exportImageChecked().
    QString err;
    if (!exportImageChecked(fileName, quality, transparent, &err, dpi))
        qWarning("Graph3D::exportImage(%s) failed: %s", qPrintable(fileName), qPrintable(err));
}

bool Graph3D::exportImageChecked(const QString &fileName, int quality, bool transparent,
                                 QString *errOut, int dpi)
{
    if (fileName.isEmpty()) {
        setGraph3DExportError(errOut, tr("Please provide a valid file name!"));
        return false;
    }
    if (!sp) {
        setGraph3DExportError(errOut, tr("The 3D plot is not initialized."));
        return false;
    }
    try {
        QImage im = renderExportImage(dpi);
        if (im.isNull()) {
            setGraph3DExportError(errOut, tr("Could not render the 3D plot."));
            return false;
        }
        if (transparent) {
            QImage rgba = im.convertToFormat(QImage::Format_ARGB32);
            const QColor bg = bgCol.isValid() ? bgCol : QColor(Qt::white);
            // Data can have the colour of the background: only what changes with it is background.
            const QColor bg2((bg.red() + 64) % 128 + (bg.red() / 128) * 128, bg.green(), bg.blue());
            const QColor savedBg = bgCol;
            sp->setBackgroundColor(Qt2GL(bg2));
            bgCol = bg2;
            const QImage other = renderExportImage(dpi).convertToFormat(QImage::Format_ARGB32);
            sp->setBackgroundColor(Qt2GL(bg));
            bgCol = savedBg;
            sp->update();
            const bool compare = other.size() == rgba.size();
            for (int y = 0; y < rgba.height(); ++y) {
                QRgb *scan = reinterpret_cast<QRgb *>(rgba.scanLine(y));
                const QRgb *scan2 =
                        compare ? reinterpret_cast<const QRgb *>(other.constScanLine(y)) : nullptr;
                for (int x = 0; x < rgba.width(); ++x) {
                    if ((scan[x] & 0x00FFFFFF) == (bg.rgb() & 0x00FFFFFF)
                        && (!scan2 || (scan2[x] & 0x00FFFFFF) == (bg2.rgb() & 0x00FFFFFF)))
                        scan[x] = 0x00000000;
                }
            }
            im = rgba;
        }
        // JPEG and BMP have no transparency: they are written on white, as 2D graphs are.
        const QString suffix = QFileInfo(fileName).suffix().toLower();
        const bool opaqueFormat = suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg")
                || suffix == QLatin1String("bmp");
        if ((!transparent || opaqueFormat) && im.hasAlphaChannel()) {
            QImage flat(im.size(), QImage::Format_RGB32);
            flat.fill(Qt::white);
            QPainter fp(&flat);
            fp.drawImage(0, 0, im);
            fp.end();
            flat.setDotsPerMeterX(im.dotsPerMeterX());
            flat.setDotsPerMeterY(im.dotsPerMeterY());
            im = std::move(flat);
        }
        QImageWriter iw;
        if (!fileName.endsWith(".png", Qt::CaseInsensitive) && quality >= 0)
            iw.setQuality(quality);
        QString why;
        if (!Plot::writeImage(iw, im, fileName, &why)) {
            setGraph3DExportError(errOut,
                                  tr("Could not write image file %1: %2")
                                          .arg(QDir::toNativeSeparators(fileName), why));
            return false;
        }
        return true;
    } catch (const std::exception &e) {
        setGraph3DExportError(errOut, QString::fromLocal8Bit(e.what()));
    } catch (...) {
        setGraph3DExportError(errOut, tr("Unknown error while exporting the 3D plot."));
    }
    return false;
}

namespace {
bool hasRendered3DForeground(const QImage &im, const QColor &bgCol)
{
    if (im.isNull() || im.width() < 16 || im.height() < 16)
        return false;
    const QImage probe = (im.format() == QImage::Format_ARGB32
                          || im.format() == QImage::Format_ARGB32_Premultiplied
                          || im.format() == QImage::Format_RGB32)
            ? im
            : im.convertToFormat(QImage::Format_ARGB32);
    const QColor effBg = bgCol.isValid() ? bgCol : QColor(Qt::white);
    const int bgR = effBg.red();
    const int bgG = effBg.green();
    const int bgB = effBg.blue();
    const int stepX = qMax(1, probe.width() / 48);
    const int stepY = qMax(1, probe.height() / 48);
    bool anyNonZero = false;
    int fgHits = 0;
    for (int y = 0; y < probe.height(); y += stepY) {
        const QRgb *line = reinterpret_cast<const QRgb *>(probe.constScanLine(y));
        for (int x = 0; x < probe.width(); x += stepX) {
            const QRgb px = line[x];
            if (px != 0u)
                anyNonZero = true;
            if (qAlpha(px) > 16) {
                const int dR = qAbs(qRed(px) - bgR);
                const int dG = qAbs(qGreen(px) - bgG);
                const int dB = qAbs(qBlue(px) - bgB);
                if (qMax(dR, qMax(dG, dB)) > 8) {
                    ++fgHits;
                    if (anyNonZero && fgHits >= 12)
                        return true;
                }
            }
        }
    }
    return false;
}

//! Every n-th point of a series longer than \a limit and, between two of them, the points that
//! stick out of their x, y or z range: a peak is never dropped.
QVector<Qwt3D::Triple> thinOutSeries(const QVector<Qwt3D::Triple> &pts, int limit)
{
    const int n = pts.size();
    const int step = n / limit;
    if (step <= 1)
        return pts;
    auto coord = [](const Qwt3D::Triple &t, int axis) {
        return axis == 0 ? t.x : (axis == 1 ? t.y : t.z);
    };
    QVector<Qwt3D::Triple> out;
    for (int i = 0; i < n; i += step) {
        out.append(pts[i]);
        const int end = qMin(i + step, n - 1);
        QVector<int> peaks;
        for (int axis = 0; axis < 3; ++axis) {
            double lo = qMin(coord(pts[i], axis), coord(pts[end], axis));
            double hi = qMax(coord(pts[i], axis), coord(pts[end], axis));
            int loRow = -1, hiRow = -1;
            for (int j = i + 1; j < end; ++j) {
                const double v = coord(pts[j], axis);
                if (v < lo) {
                    lo = v;
                    loRow = j;
                } else if (v > hi) {
                    hi = v;
                    hiRow = j;
                }
            }
            for (int row : { loRow, hiRow }) {
                if (row >= 0 && !peaks.contains(row))
                    peaks.append(row);
            }
        }
        std::sort(peaks.begin(), peaks.end());
        for (int row : peaks)
            out.append(pts[row]);
    }
    if ((n - 1) % step != 0)
        out.append(pts.last());
    return out;
}

//! Positions (in cells) of the grid lines along a matrix axis of \a n cells from \a start to
//! \a end that are inside the axis range lo..hi: every cell, or evenly spaced ones when there are
//! many. With \a cut a range limit between two cells is a grid line, too.
QVector<double> gridLinePositions(int n, double start, double end, double lo, double hi,
                                  int resolution, bool cut)
{
    double first = 0.0, last = n - 1.0;
    if (end != start) {
        const double a = (lo - start) / (end - start) * (n - 1);
        const double b = (hi - start) / (end - start) * (n - 1);
        first = qMax(first, qMin(a, b));
        last = qMin(last, qMax(a, b));
    }
    QVector<double> out;
    if (!(first <= last))
        return out;
    const double eps = 1e-6; // of a cell
    const int c0 = int(std::ceil(first - eps));
    const int c1 = int(std::floor(last + eps));
    if (cut && c0 - first > eps)
        out.append(first);
    if (c1 > c0) {
        const int count = qBound(2, (c1 - c0) / qMax(1, resolution) + 1, 60);
        for (int i = 0; i < count; ++i)
            out.append(c0 + qRound(double(i) * double(c1 - c0) / double(count - 1)));
    } else if (c1 == c0) {
        out.append(c0);
    }
    if (cut && last - c1 > eps)
        out.append(last);
    return out;
}

//! The part t0..t1 of the segment a-b inside the box lo..hi; false when there is none.
bool clipSegment(const Qwt3D::Triple &a, const Qwt3D::Triple &b, const Qwt3D::Triple &lo,
                 const Qwt3D::Triple &hi, double &t0, double &t1)
{
    t0 = 0.0;
    t1 = 1.0;
    const double from[3] = { a.x, a.y, a.z }, to[3] = { b.x, b.y, b.z };
    const double low[3] = { lo.x, lo.y, lo.z }, high[3] = { hi.x, hi.y, hi.z };
    for (int i = 0; i < 3; ++i) {
        const double d = to[i] - from[i];
        if (d == 0.0) {
            if (from[i] < low[i] || from[i] > high[i])
                return false;
            continue;
        }
        const double u = (low[i] - from[i]) / d;
        const double v = (high[i] - from[i]) / d;
        t0 = qMax(t0, qMin(u, v));
        t1 = qMin(t1, qMax(u, v));
    }
    return t0 <= t1;
}

QImage renderFallback3DImage(const QSize &fbSize, double renderScale,
                             Qwt3D::SurfacePlot *sp, Qwt3D::StandardColor *colMap,
                             Matrix *mat, UserFunction *func, Table *tbl,
                             const QString &plotAssoc, Qwt3D::PLOTSTYLE style_,
                             Graph3D::PointStyle pointStyle, double pointSize,
                             double baseZoom, double alphaVal,
                             const QColor &bgCol, const QColor &axesCol,
                             const QColor &meshCol, const QColor &gridCol,
                             const QColor &numCol, const QColor &labelsCol,
                             const QColor &titleCol, const QColor &fromColor,
                             const QColor &toColor, const QFont &titleFnt,
                             const QFont &labelFont, const QString &title,
                             const QStringList &labels, const QVector<int> &scaleType,
                             bool legendOn)
{
    QImage im(fbSize, QImage::Format_ARGB32);
    const QColor effBg = bgCol.isValid() ? bgCol : QColor(Qt::white);
    im.fill(effBg);
    if (!sp)
        return im;

    QPainter p(&im);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    const int w = fbSize.width();
    const int h = fbSize.height();

    // The box is the range of the axes: that of the data, or the one set by the user.
    Qwt3D::Triple boxMin = sp->coordinates()->first(), boxMax = sp->coordinates()->second();
    if (!(boxMin != boxMax)) {
        boxMin = sp->hull().minVertex;
        boxMax = sp->hull().maxVertex;
    }
    double xLo = qMin(boxMin.x, boxMax.x), xHi = qMax(boxMin.x, boxMax.x);
    double yLo = qMin(boxMin.y, boxMax.y), yHi = qMax(boxMin.y, boxMax.y);
    double zLo = qMin(boxMin.z, boxMax.z), zHi = qMax(boxMin.z, boxMax.z);
    const bool xFlat = isFlatRange(xLo, xHi), yFlat = isFlatRange(yLo, yHi),
               zFlat = isFlatRange(zLo, zHi);

    // Extract raw 3D sample data. Only what is inside the box is kept: surfaces are clamped to its
    // Z range (as the OpenGL plot does), points outside are left out.
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
    const bool pointGrid = (style_ == Qwt3D::USER && pointStyle != Graph3D::None);
    const bool bars = (pointStyle == Graph3D::VerticalBars);
    struct GridSample {
        int cols = 0;
        int rows = 0;
        QVector<Qwt3D::Triple> pts; // row-major [r * cols + c]; z is NaN where nothing is drawn
    } grid;
    QVector<Qwt3D::Triple> scatterPts;
    bool isTrajectory = false;
    // A bar goes from its foot to its value: the part of it that is in the box is drawn.
    const double barFoot = scaleType.value(2) != 0 ? zLo : qBound(zLo, 0.0, zHi);
    auto outsideZ = [&](double z) {
        const double eps = 1e-9 * (zHi - zLo);
        return (z < zLo - eps && !(bars && barFoot > zLo)) || (z > zHi + eps && !(bars && barFoot < zHi));
    };
    auto zInBox = [&](double z) {
        if (!std::isfinite(z) || (pointGrid && outsideZ(z)))
            return kNaN;
        return qBound(zLo, z, zHi);
    };

    if (mat && mat->numCols() > 1 && mat->numRows() > 1) {
        const int mc = mat->numCols();
        const int mr = mat->numRows();
        // Column 0 is at xStart() and row 0 at yStart(), whichever end is larger.
        const double mxs = mat->xStart(), mxe = mat->xEnd();
        const double mys = mat->yStart(), mye = mat->yEnd();
        if (isFlatRange(xLo, xHi)) {
            xLo = qMin(mxs, mxe);
            xHi = qMax(mxs, mxe);
        }
        if (isFlatRange(yLo, yHi)) {
            yLo = qMin(mys, mye);
            yHi = qMax(mys, mye);
        }
        widenFlatRange(xLo, xHi);
        widenFlatRange(yLo, yHi);
        widenFlatRange(zLo, zHi);
        const QVector<double> colPos = gridLinePositions(mc, mxs, mxe, xLo, xHi, sp->resolution(),
                                                         !pointGrid);
        const QVector<double> rowPos = gridLinePositions(mr, mys, mye, yLo, yHi, sp->resolution(),
                                                         !pointGrid);
        grid.cols = colPos.size();
        grid.rows = rowPos.size();
        grid.pts.reserve(grid.cols * grid.rows);
        auto nodeAt = [&](double row, double col) {
            const int r0 = int(row), c0 = int(col);
            const double tr = row - r0, tc = col - c0;
            double z = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double weight = ((k & 1) ? tr : 1.0 - tr) * ((k & 2) ? tc : 1.0 - tc);
                if (weight > 0.0)
                    z += weight * mat->cell(r0 + (k & 1), c0 + ((k & 2) ? 1 : 0));
            }
            return Qwt3D::Triple(mxs + (mxe - mxs) * col / double(mc - 1),
                                 mys + (mye - mys) * row / double(mr - 1), zInBox(z));
        };
        for (double row : rowPos) {
            for (double col : colPos)
                grid.pts.append(nodeAt(row, col));
        }
        // The cells between the grid lines of a large matrix: one that is higher or lower than
        // all grid points around it takes the place of the nearest one, so no peak is lost.
        const QVector<Qwt3D::Triple> sampled = grid.pts;
        auto cellsAround = [](const QVector<double> &pos, int i, int &from, int &to) {
            from = i > 0 ? int(std::floor(0.5 * (pos[i - 1] + pos[i]))) + 1
                         : int(std::ceil(pos[i]));
            to = int(std::floor(i + 1 < pos.size() ? 0.5 * (pos[i] + pos[i + 1]) : pos[i]));
        };
        for (int r = 0; r < grid.rows; ++r) {
            int r0 = 0, r1 = 0;
            cellsAround(rowPos, r, r0, r1);
            for (int c = 0; c < grid.cols; ++c) {
                int c0 = 0, c1 = 0;
                cellsAround(colPos, c, c0, c1);
                if (r0 >= r1 && c0 >= c1)
                    continue; // no cell but the grid point itself
                double lo = std::numeric_limits<double>::infinity(), hi = -lo;
                for (int nr = qMax(0, r - 1); nr <= qMin(grid.rows - 1, r + 1); ++nr) {
                    for (int nc = qMax(0, c - 1); nc <= qMin(grid.cols - 1, c + 1); ++nc) {
                        const double z = sampled[nr * grid.cols + nc].z;
                        if (std::isfinite(z)) {
                            lo = qMin(lo, z);
                            hi = qMax(hi, z);
                        }
                    }
                }
                double excess = 0.0;
                for (int mrow = r0; mrow <= r1; ++mrow) {
                    for (int mcol = c0; mcol <= c1; ++mcol) {
                        const double z = zInBox(mat->cell(mrow, mcol));
                        const double e = qMax(z - hi, lo - z);
                        if (std::isfinite(z) && e > excess) {
                            excess = e;
                            // The outline of the surface stays where it is.
                            const bool edgeRow = (r == 0 || r == grid.rows - 1);
                            const bool edgeCol = (c == 0 || c == grid.cols - 1);
                            grid.pts[r * grid.cols + c] = nodeAt(mrow, mcol);
                            if (edgeRow)
                                grid.pts[r * grid.cols + c].y = sampled[r * grid.cols + c].y;
                            if (edgeCol)
                                grid.pts[r * grid.cols + c].x = sampled[r * grid.cols + c].x;
                        }
                    }
                }
            }
        }
    } else if (func) {
        widenFlatRange(xLo, xHi);
        widenFlatRange(yLo, yHi);
        widenFlatRange(zLo, zHi);
        // The mesh of addFunction(), from which an automatic Z range is taken as well.
        grid.cols = qMax(2, 40 / qMax(1, sp->resolution()) + 1);
        grid.rows = qMax(2, 30 / qMax(1, sp->resolution()) + 1);
        grid.pts.reserve(grid.cols * grid.rows);
        for (int r = 0; r < grid.rows; ++r) {
            const double yv = yLo + (yHi - yLo) * double(r) / double(grid.rows - 1);
            for (int c = 0; c < grid.cols; ++c) {
                const double xv = xLo + (xHi - xLo) * double(c) / double(grid.cols - 1);
                grid.pts.append(Qwt3D::Triple(xv, yv, zInBox((*func)(xv, yv))));
            }
        }
    } else if (tbl) {
        int xc = -1, yc = -1, zc = -1;
        bool isXYZ = false;
        if (parsePlotAssociationColumns(tbl, plotAssoc, xc, yc, zc, isXYZ)) {
            // A ribbon has X and one value column (its Z); its width is the Y range.
            Column *cX = tbl->column(xc);
            Column *cY = isXYZ ? tbl->column(yc) : nullptr;
            Column *cZ = tbl->column(isXYZ ? zc : yc);
            QVector<Qwt3D::Triple> pts;
            const int n = (cX && cZ && (cY || !isXYZ)) ? tbl->numRows() : 0;
            for (int r = 0; r < n; ++r) {
                if (cX->isInvalid(r) || cX->isMasked(r) || cZ->isInvalid(r) || cZ->isMasked(r)
                    || (cY && (cY->isInvalid(r) || cY->isMasked(r)))) {
                    continue;
                }
                const Qwt3D::Triple t(tbl->cell(r, xc), cY ? tbl->cell(r, yc) : 0.0,
                                      tbl->cell(r, isXYZ ? zc : yc));
                if (std::isfinite(t.x) && std::isfinite(t.y) && std::isfinite(t.z))
                    pts.append(t);
            }
            widenFlatRange(xLo, xHi);
            widenFlatRange(yLo, yHi);
            widenFlatRange(zLo, zHi);
            const Qwt3D::Triple eps(1e-9 * (xHi - xLo), 1e-9 * (yHi - yLo), 1e-9 * (zHi - zLo));
            if (isXYZ) {
                isTrajectory = (pointStyle == Graph3D::None);
                for (const Qwt3D::Triple &t : thinOutSeries(pts, 20000)) {
                    if (isTrajectory) { // its lines are cut at the box when they are drawn
                        scatterPts.append(t);
                        continue;
                    }
                    if (t.x < xLo - eps.x || t.x > xHi + eps.x || t.y < yLo - eps.y
                        || t.y > yHi + eps.y || outsideZ(t.z))
                        continue;
                    scatterPts.append(Qwt3D::Triple(t.x, t.y, qBound(zLo, t.z, zHi)));
                }
            } else {
                const double inf = std::numeric_limits<double>::infinity();
                const Qwt3D::Triple lo(xLo - eps.x, -inf, -inf), hi(xHi + eps.x, inf, inf);
                double t0 = 0.0, t1 = 0.0;
                QVector<Qwt3D::Triple> inRange;
                for (int i = 0; i < pts.size(); ++i) {
                    if ((i > 0 && clipSegment(pts[i - 1], pts[i], lo, hi, t0, t1))
                        || (i + 1 < pts.size() && clipSegment(pts[i], pts[i + 1], lo, hi, t0, t1)))
                        inRange.append(pts[i]);
                }
                inRange = thinOutSeries(inRange, 120);
                QVector<Qwt3D::Triple> rowA, rowB;
                auto addColumn = [&](double x, double z) {
                    rowA.append(Qwt3D::Triple(x, yLo, z));
                    rowB.append(Qwt3D::Triple(x, yHi, z));
                };
                for (int i = 0; i + 1 < inRange.size(); ++i) {
                    const Qwt3D::Triple &a = inRange[i], &b = inRange[i + 1];
                    if (!clipSegment(a, b, lo, hi, t0, t1))
                        continue;
                    if (rowA.isEmpty() || t0 > 0.0) {
                        if (!rowA.isEmpty())
                            addColumn(rowA.last().x, kNaN); // the ribbon left the box in between
                        addColumn(a.x + t0 * (b.x - a.x), qBound(zLo, a.z + t0 * (b.z - a.z), zHi));
                    }
                    addColumn(a.x + t1 * (b.x - a.x), qBound(zLo, a.z + t1 * (b.z - a.z), zHi));
                }
                if (rowA.size() >= 2) {
                    grid.cols = rowA.size();
                    grid.rows = 2;
                    grid.pts = rowA + rowB;
                }
            }
        }
    }

    widenFlatRange(xLo, xHi);
    widenFlatRange(yLo, yHi);
    widenFlatRange(zLo, zHi);

    const double rxDeg = (sp->xRotation() - 90.0) * M_PI / 180.0;
    const double ryDeg = sp->yRotation() * M_PI / 180.0;
    const double rzDeg = sp->zRotation() * M_PI / 180.0;
    const double cxR = std::cos(rxDeg), sxR = std::sin(rxDeg);
    const double cyR = std::cos(ryDeg), syR = std::sin(ryDeg);
    const double czR = std::cos(rzDeg), szR = std::sin(rzDeg);

    // findBestLayout() scales every axis to a length of 1; it leaves the scale of a flat one at 1.
    const double sxSpan = (xFlat ? 1.0 : xHi - xLo) * std::fabs(sp->xScale());
    const double sySpan = (yFlat ? 1.0 : yHi - yLo) * std::fabs(sp->yScale());
    const double szSpan = (zFlat ? 1.0 : zHi - zLo) * std::fabs(sp->zScale());
    double maxSpan = qMax(sxSpan, qMax(sySpan, szSpan));
    if (!(maxSpan > 0.0))
        maxSpan = 1.0;
    const double axRatio = qBound(0.45, sxSpan / maxSpan, 1.25);
    const double ayRatio = qBound(0.45, sySpan / maxSpan, 1.25);
    const double azRatio = qBound(0.45, szSpan / maxSpan, 1.25);

    struct ProjPt {
        QPointF pt;
        double depth = 0.0;
    };
    auto projNorm = [&](double wx, double wy, double wz) -> ProjPt {
        const double nx = ((wx - xLo) / (xHi - xLo) - 0.5) * 2.0 * axRatio;
        const double ny = ((wy - yLo) / (yHi - yLo) - 0.5) * 2.0 * ayRatio;
        const double nz = ((wz - zLo) / (zHi - zLo) - 0.5) * 2.0 * azRatio;
        const double x1 = nx * czR - ny * szR;
        const double y1 = nx * szR + ny * czR;
        const double z1 = nz;
        const double x2 = x1 * cyR + z1 * syR;
        const double y2 = y1;
        const double z2 = -x1 * syR + z1 * cyR;
        const double x3 = x2;
        const double y3 = y2 * cxR - z2 * sxR;
        const double z3 = y2 * sxR + z2 * cxR;
        const double persp = sp->ortho() ? 1.0 : (1.0 / qMax(0.45, 1.0 - 0.14 * z3));
        return { QPointF(x3 * persp, -y3 * persp), z3 };
    };

    // The numbers of the floor go along its front edge (below the box) and the edge to the right of
    // it: X and Y, or Y and X when the box is turned.
    const QPointF floorXY[4] = { { xLo, yLo }, { xHi, yLo }, { xHi, yHi }, { xLo, yHi } };
    int front = 0;
    double frontY = 0.0;
    for (int i = 0; i < 4; ++i) {
        const QPointF &a = floorXY[i], &b = floorXY[(i + 1) % 4];
        const double midY = 0.5 * (projNorm(a.x(), a.y(), zLo).pt.y()
                                   + projNorm(b.x(), b.y(), zLo).pt.y());
        if (i == 0 || midY > frontY + 1e-3) {
            front = i;
            frontY = midY;
        }
    }
    const QPointF cFrontL = floorXY[front], cFrontR = floorXY[(front + 1) % 4];
    const QPointF cRight = floorXY[(front + 2) % 4], cLeft = floorXY[(front + 3) % 4];
    const bool turned = (front % 2) != 0; // the front edge is a Y edge

    // Four digits, or as many as it takes to read an end of the range to about 0.1 % of its width
    // (1000.1 .. 1000.4 is not "1000" .. "1000").
    auto fmtNum = [](double v, double lo, double hi) {
        const double span = hi - lo;
        if (std::fabs(v) < 1e-12 * span)
            v = 0.0;
        const double ratio = qMax(std::fabs(lo), std::fabs(hi)) / span;
        return QString::number(v, 'g', qBound(4, int(std::ceil(std::log10(ratio))) + 3, 15));
    };
    // Grey text as in the OpenGL picture: the coloured fringes of ClearType have no place in a
    // figure, and differ with the settings of Windows.
    const auto greyText = QFont::StyleStrategy(QFont::PreferAntialias | QFont::NoSubpixelAntialias);
    QFont numF = labelFont;
    numF.setStyleStrategy(greyText);
    numF.setPointSizeF(qMax(8.0, 9.5 * renderScale));
    const QFontMetricsF numFm(numF);
    QFont lblF = labelFont;
    lblF.setStyleStrategy(greyText);
    lblF.setPointSizeF(qMax(9.5, 11.0 * renderScale));
    const QFontMetricsF lblFm(lblF);

    // From here on "x" is the axis along the front edge and "y" the one along the right edge.
    auto axisNum = [&](int axis, double v, double lo, double hi) {
        // as LogScale::ticLabel()
        return scaleType.value(axis) != 0 ? QString::number(std::pow(10.0, v)) : fmtNum(v, lo, hi);
    };
    auto cornerNum = [&](const QPointF &c, bool alongY) {
        return alongY ? axisNum(1, c.y(), yLo, yHi) : axisNum(0, c.x(), xLo, xHi);
    };
    const QString xLoText = cornerNum(cFrontL, turned);
    const QString xHiText = cornerNum(cFrontR, turned);
    const QString yLoText = cornerNum(cFrontR, !turned);
    const QString yHiText = cornerNum(cRight, !turned);
    const QString zLoText = axisNum(2, zLo, zLo, zHi);
    const QString zHiText = axisNum(2, zHi, zLo, zHi);
    QString xTitle = labels.size() > 0 ? labels.at(0) : QStringLiteral("X");
    QString yTitle = labels.size() > 1 ? labels.at(1) : QStringLiteral("Y");
    if (turned)
        std::swap(xTitle, yTitle);
    const QString zTitle = labels.size() > 2 ? labels.at(2) : QStringLiteral("Z");

    const double xTickW0 = qMax(80.0 * renderScale,
                                numFm.horizontalAdvance(xLoText) + 10.0 * renderScale);
    const double xTickW1 = qMax(80.0 * renderScale,
                                numFm.horizontalAdvance(xHiText) + 10.0 * renderScale);
    const double xTickYOff = 4.0 * renderScale;
    const double xTickH = qMax(20.0 * renderScale, numFm.height() + 2.0 * renderScale);
    const double xTitleW = qBound(140.0 * renderScale,
                                  lblFm.horizontalAdvance(xTitle) + 16.0 * renderScale,
                                  qMax(140.0 * renderScale, double(w) - 16.0 * renderScale));
    const double xTitleH = qMax(22.0 * renderScale, lblFm.height() + 4.0 * renderScale);
    const double yTickW = qMax(42.0 * renderScale,
                               qMax(numFm.horizontalAdvance(yLoText),
                                    numFm.horizontalAdvance(yHiText))
                                       + 6.0 * renderScale);
    const double yTickH = 20.0 * renderScale;
    const double yTitleW = qMax(48.0 * renderScale, lblFm.horizontalAdvance(yTitle) + 8.0 * renderScale);
    const double yTitleH = qMax(22.0 * renderScale, lblFm.height() + 4.0 * renderScale);
    const double zTextW = qMax(numFm.horizontalAdvance(zLoText), numFm.horizontalAdvance(zHiText));
    const double zTitleW = qMax(48.0 * renderScale, lblFm.horizontalAdvance(zTitle) + 8.0 * renderScale);
    const double leftTickGap = (pointStyle == Graph3D::VerticalBars) ? (10.0 * renderScale)
                                                                     : (6.0 * renderScale);
    const double leftTickW = qMax(78.0 * renderScale, zTextW + 6.0 * renderScale);
    // Reserve horizontal margins for left Z-axis tick/title labels and right Y-tick/title + colorbar
    // so neither side overflows the image bounds or clamps Y title onto Y ticks.
    const double leftMarginW = qMin(double(w) * 0.28,
                                    qMax(76.0 * renderScale,
                                         qMax(leftTickW, zTitleW) + 24.0 * renderScale));
    const double cbTextW = qMax(54.0 * renderScale, zTextW + 4.0 * renderScale);
    const double cbBarW = qMax(14.0, 16.0 * renderScale);
    const double yOutReserve = 14.0 * renderScale + yTickW + 10.0 * renderScale + yTitleW;
    const double cbReserve =
            legendOn ? (cbBarW + cbTextW + 26.0 * renderScale) : (8.0 * renderScale);
    const double rightMarginW = qMin(double(w) * 0.44,
                                     cbReserve + qMin(double(w) * 0.34, yOutReserve));
    const double availW = qMax(120.0, double(w) - leftMarginW - rightMarginW);

    const double zoomRel = (baseZoom > 0.0 && std::isfinite(sp->zoom() / baseZoom))
            ? qBound(0.35, sp->zoom() / baseZoom, 2.5)
            : 1.0;

    // Fit the full 8-corner 3D bounding envelope plus tick/title margins inside [0, w) x [0, h).
    double uMinX = std::numeric_limits<double>::infinity();
    double uMaxX = -std::numeric_limits<double>::infinity();
    double uMinY = std::numeric_limits<double>::infinity();
    double uMaxY = -std::numeric_limits<double>::infinity();
    for (int i = 0; i < 8; ++i) {
        const ProjPt up = projNorm((i & 1) ? xHi : xLo, (i & 2) ? yHi : yLo, (i & 4) ? zHi : zLo);
        uMinX = qMin(uMinX, up.pt.x());
        uMaxX = qMax(uMaxX, up.pt.x());
        uMinY = qMin(uMinY, up.pt.y());
        uMaxY = qMax(uMaxY, up.pt.y());
    }
    const ProjPt uX0 = projNorm(cFrontL.x(), cFrontL.y(), zLo);
    const ProjPt uX1 = projNorm(cFrontR.x(), cFrontR.y(), zLo);
    const double uXMidY = 0.5 * (uX0.pt.y() + uX1.pt.y());
    // Reserve top space for title (even when exportVectorImpl clears `title` for vector overlay).
    const double topPadBox =
            (title.trimmed().isEmpty() ? 30.0 : 42.0) * renderScale + 12.0 * renderScale;
    struct BotBound {
        double uY;
        double pad;
    };
    const BotBound botBounds[] = {
        { uMaxY, 8.0 * renderScale },
        { uX0.pt.y(), xTickYOff + xTickH + xTitleH + 12.0 * renderScale },
        { uX1.pt.y(), xTickYOff + xTickH + xTitleH + 12.0 * renderScale },
        { uXMidY, 26.0 * renderScale + xTitleH + 8.0 * renderScale }
    };
    double fitRY = double(h) * 0.38;
    for (const BotBound &bb : botBounds) {
        const double du = bb.uY - uMinY;
        if (du > 1e-6) {
            const double spanH = qMax(36.0, double(h) - topPadBox - bb.pad);
            fitRY = qMin(fitRY, spanH / du);
        }
    }
    const double fitRX = availW / qMax(1e-6, uMaxX - uMinX);
    const double baseViewR = qMax(24.0, qMin(fitRX, fitRY) * 0.95);
    const double viewR = baseViewR * zoomRel;

    const double minCenterY = topPadBox - uMinY * baseViewR;
    double maxCenterY = double(h) - 8.0 * renderScale - uMaxY * baseViewR;
    for (const BotBound &bb : botBounds)
        maxCenterY = qMin(maxCenterY, double(h) - bb.pad - bb.uY * baseViewR);
    const double baseCenterY = 0.5 * (minCenterY + qMax(minCenterY, maxCenterY));
    const double baseCenterX = leftMarginW + 0.5 * availW - 0.5 * (uMinX + uMaxX) * baseViewR;
    const double centerX = baseCenterX + sp->xViewportShift() * w * 0.4;
    const double centerY = baseCenterY - sp->yViewportShift() * h * 0.4;

    auto projectWorld = [&](double wx, double wy, double wz) -> ProjPt {
        const ProjPt up = projNorm(wx, wy, wz);
        return { QPointF(centerX + up.pt.x() * viewR, centerY + up.pt.y() * viewR), up.depth };
    };

    // The colours span the Z axis, as the colour bar says.
    Qwt3D::ColorVector colors;
    if (Qwt3D::Color *map = colMap ? colMap : const_cast<Qwt3D::Color *>(sp->dataColor()))
        map->createVector(colors);
    auto mapZColor = [&](double wz) -> QColor {
        const double t = qBound(0.0, (wz - zLo) / (zHi - zLo), 1.0);
        if (!colors.empty()) {
            const Qwt3D::RGBA rgba = colors[size_t((colors.size() - 1) * t)];
            if (std::isfinite(rgba.r) && std::isfinite(rgba.g) && std::isfinite(rgba.b)) {
                return QColor::fromRgbF(qBound(0.0, rgba.r, 1.0), qBound(0.0, rgba.g, 1.0),
                                        qBound(0.0, rgba.b, 1.0), qBound(0.15, alphaVal, 1.0));
            }
        }
        // Match Qwt3D::StandardColor default polarity: low Z = blue, high Z = red
        return QColor::fromRgbF(t, 0.25 * t, 1.0 - t, qBound(0.15, alphaVal, 1.0));
    };

    // Draw 3D coordinate bounding box & back grid
    const QColor effAxes = axesCol.isValid() ? axesCol : QColor(Qt::black);
    const QColor effGrid = gridCol.isValid() ? gridCol : QColor(200, 200, 200);
    const QColor effMesh = meshCol.isValid() ? meshCol : QColor(30, 30, 30);
    const QColor effNum = numCol.isValid() ? numCol : QColor(Qt::black);
    const QColor effLbl = labelsCol.isValid() ? labelsCol : QColor(Qt::black);

    ProjPt boxCorners[8];
    for (int i = 0; i < 8; ++i) {
        boxCorners[i] = projectWorld((i & 1) ? xHi : xLo, (i & 2) ? yHi : yLo,
                                     (i & 4) ? zHi : zLo);
    }
    static const int kBoxEdges[12][2] = {
        { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, // X edges
        { 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 }, // Y edges
        { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }  // Z edges
    };
    // Find back-most corner to hide grid behind data
    int backIdx = 0;
    for (int i = 1; i < 8; ++i) {
        if (boxCorners[i].depth < boxCorners[backIdx].depth)
            backIdx = i;
    }
    const Qwt3D::COORDSTYLE coordStyle = sp->coordinates()->style();
    p.setOpacity(coordStyle == Qwt3D::NOCOORD ? 0.0 : 1.0);
    p.setPen(QPen(effGrid, qMax(0.7, 0.7 * renderScale), Qt::DotLine));
    for (int g = 1; g <= 3; ++g) {
        const double f = 0.25 * double(g);
        const double gx = xLo + f * (xHi - xLo);
        const double gy = yLo + f * (yHi - yLo);
        const double gz = zLo + f * (zHi - zLo);
        p.drawLine(projectWorld(gx, yLo, zLo).pt, projectWorld(gx, yHi, zLo).pt);
        p.drawLine(projectWorld(xLo, gy, zLo).pt, projectWorld(xHi, gy, zLo).pt);
        const double yBack = (backIdx & 2) ? yHi : yLo;
        const double xBack = (backIdx & 1) ? xHi : xLo;
        p.drawLine(projectWorld(xLo, yBack, gz).pt, projectWorld(xHi, yBack, gz).pt);
        p.drawLine(projectWorld(xBack, yLo, gz).pt, projectWorld(xBack, yHi, gz).pt);
    }
    p.setPen(QPen(effAxes, qMax(1.0, 1.0 * renderScale)));
    for (int e = 0; e < 12; ++e) {
        const int a = kBoxEdges[e][0];
        const int b = kBoxEdges[e][1];
        if (coordStyle == Qwt3D::FRAME) { // only the edges with the numbers
            static const int kCorner[4] = { 0, 1, 3, 2 }; // floorXY[i] as a corner of the box
            const int c0 = kCorner[front], c1 = kCorner[(front + 1) % 4];
            const int c2 = kCorner[(front + 2) % 4], c3 = kCorner[(front + 3) % 4];
            auto isEdge = [a, b](int from, int to) {
                return (a == from && b == to) || (a == to && b == from);
            };
            if (!isEdge(c0, c1) && !isEdge(c1, c2) && !isEdge(c3, c3 + 4))
                continue;
        }
        if (a != (backIdx ^ 7) && b != (backIdx ^ 7)) // skip front-most corner edges that occlude view
            p.drawLine(boxCorners[a].pt, boxCorners[b].pt);
    }

    // Draw actual 3D geometry with depth sorting
    p.setOpacity(1.0);
    QVector<QRectF> silhouetteRects;
    QVector<QLineF> silhouetteSegs;
    silhouetteSegs.reserve(12);
    for (int e = 0; e < 12; ++e) {
        silhouetteSegs.append(
                QLineF(boxCorners[kBoxEdges[e][0]].pt, boxCorners[kBoxEdges[e][1]].pt));
    }
    struct QuadPrimitive {
        QPolygonF poly;
        double depth = 0.0;
        QColor fill;
    };
    if (!grid.pts.isEmpty()) {
        if (pointGrid) {
            struct PtPrim {
                ProjPt p;
                ProjPt base;
                double z = 0.0;
            };
            QVector<PtPrim> prims;
            prims.reserve(grid.pts.size());
            for (const Qwt3D::Triple &t : grid.pts) {
                if (std::isfinite(t.z))
                    prims.append({ projectWorld(t.x, t.y, t.z), projectWorld(t.x, t.y, barFoot), t.z });
            }
            std::sort(prims.begin(), prims.end(),
                      [](const PtPrim &a, const PtPrim &b) { return a.p.depth < b.p.depth; });
            const double rad = qMax(2.5, 3.0 * renderScale);
            silhouetteRects.reserve(prims.size());
            for (const PtPrim &pr : prims) {
                const QColor c = mapZColor(pr.z);
                if (pointStyle == Graph3D::VerticalBars) {
                    p.setPen(QPen(c.darker(135), qMax(1.0, renderScale)));
                    p.setBrush(c);
                    const double rawH = pr.base.pt.y() - pr.p.pt.y();
                    const double hBar = qMax(1.5, std::fabs(rawH));
                    const double topY = (rawH >= 0.0) ? (pr.base.pt.y() - hBar) : pr.base.pt.y();
                    const QRectF barRect(pr.p.pt.x() - rad, topY, 2.0 * rad, hBar);
                    p.drawRect(barRect);
                    silhouetteRects.append(barRect);
                } else {
                    p.setPen(QPen(c.darker(140), qMax(0.8, 0.8 * renderScale)));
                    p.setBrush(c);
                    p.drawEllipse(pr.p.pt, rad, rad);
                    silhouetteRects.append(
                            QRectF(pr.p.pt.x() - rad, pr.p.pt.y() - rad, 2.0 * rad, 2.0 * rad));
                }
            }
        } else {
            QVector<QuadPrimitive> quads;
            quads.reserve((grid.rows - 1) * (grid.cols - 1));
            for (int r = 0; r < grid.rows - 1; ++r) {
                for (int c = 0; c < grid.cols - 1; ++c) {
                    const Qwt3D::Triple &t00 = grid.pts[r * grid.cols + c];
                    const Qwt3D::Triple &t10 = grid.pts[r * grid.cols + c + 1];
                    const Qwt3D::Triple &t11 = grid.pts[(r + 1) * grid.cols + c + 1];
                    const Qwt3D::Triple &t01 = grid.pts[(r + 1) * grid.cols + c];
                    if (!std::isfinite(t00.z + t10.z + t11.z + t01.z))
                        continue; // a missing cell is a hole
                    const ProjPt p00 = projectWorld(t00.x, t00.y, t00.z);
                    const ProjPt p10 = projectWorld(t10.x, t10.y, t10.z);
                    const ProjPt p11 = projectWorld(t11.x, t11.y, t11.z);
                    const ProjPt p01 = projectWorld(t01.x, t01.y, t01.z);
                    QPolygonF poly;
                    poly << p00.pt << p10.pt << p11.pt << p01.pt;
                    const double avgZ = 0.25 * (t00.z + t10.z + t11.z + t01.z);
                    const double avgDepth = 0.25 * (p00.depth + p10.depth + p11.depth + p01.depth);
                    QColor fill = (style_ == Qwt3D::HIDDENLINE) ? effBg : mapZColor(avgZ);
                    if (style_ == Qwt3D::WIREFRAME)
                        fill = Qt::transparent;
                    quads.append({ poly, avgDepth, fill });
                    silhouetteRects.append(poly.boundingRect());
                }
            }
            std::sort(quads.begin(), quads.end(), [](const QuadPrimitive &a, const QuadPrimitive &b) {
                return a.depth < b.depth;
            });
            const bool drawMesh = (style_ != Qwt3D::FILLED);
            const QPen meshPen(effMesh,
                               qMax(0.6, 0.7 * renderScale) * qMax(1.0, sp->meshLineWidth()));
            for (const QuadPrimitive &q : quads) {
                p.setPen(drawMesh ? meshPen : QPen(q.fill, 0.5));
                p.setBrush(q.fill == Qt::transparent ? Qt::NoBrush : QBrush(q.fill));
                p.drawPolygon(q.poly);
            }
        }
    } else if (!scatterPts.isEmpty()) {
        if (isTrajectory && scatterPts.size() >= 2) {
            const Qwt3D::Triple eps(1e-9 * (xHi - xLo), 1e-9 * (yHi - yLo), 1e-9 * (zHi - zLo));
            const Qwt3D::Triple lo(xLo - eps.x, yLo - eps.y, zLo - eps.z);
            const Qwt3D::Triple hi(xHi + eps.x, yHi + eps.y, zHi + eps.z);
            for (int i = 0; i + 1 < scatterPts.size(); ++i) {
                const Qwt3D::Triple &a = scatterPts[i], &b = scatterPts[i + 1];
                double t0 = 0.0, t1 = 0.0;
                if (!clipSegment(a, b, lo, hi, t0, t1))
                    continue;
                const Qwt3D::Triple from = a + (b - a) * t0, to = a + (b - a) * t1;
                const ProjPt p0 = projectWorld(from.x, from.y, from.z);
                const ProjPt p1 = projectWorld(to.x, to.y, to.z);
                const QColor c = mapZColor(0.5 * (from.z + to.z));
                p.setPen(QPen(c, qMax(1.5, 1.5 * renderScale)));
                p.drawLine(p0.pt, p1.pt);
                silhouetteSegs.append(QLineF(p0.pt, p1.pt));
            }
        } else {
            struct ScatterPrim {
                ProjPt p;
                ProjPt base;
                double z = 0.0;
            };
            QVector<ScatterPrim> prims;
            prims.reserve(scatterPts.size());
            for (const Qwt3D::Triple &t : scatterPts)
                prims.append({ projectWorld(t.x, t.y, t.z), projectWorld(t.x, t.y, barFoot), t.z });
            std::sort(prims.begin(), prims.end(), [](const ScatterPrim &a, const ScatterPrim &b) {
                return a.p.depth < b.p.depth;
            });
            const double dotR = qMax(2.5, (pointSize > 0.0 ? 0.5 * pointSize : 3.5) * renderScale);
            silhouetteRects.reserve(prims.size());
            for (const ScatterPrim &pr : prims) {
                const QColor c = mapZColor(pr.z);
                if (pointStyle == Graph3D::VerticalBars) {
                    const double barW = qMax(3.0, 4.0 * renderScale);
                    p.setPen(QPen(c.darker(140), qMax(0.8, renderScale)));
                    p.setBrush(c);
                    const double rawH = pr.base.pt.y() - pr.p.pt.y();
                    const double hBar = qMax(1.5, std::fabs(rawH));
                    const double topY = (rawH >= 0.0) ? (pr.base.pt.y() - hBar) : pr.base.pt.y();
                    const QRectF barRect(pr.p.pt.x() - 0.5 * barW, topY, barW, hBar);
                    p.drawRect(barRect);
                    silhouetteRects.append(barRect);
                } else if (pointStyle == Graph3D::HairCross) {
                    p.setPen(QPen(c, qMax(1.2, 1.2 * renderScale)));
                    p.drawLine(QPointF(pr.p.pt.x() - dotR, pr.p.pt.y()),
                               QPointF(pr.p.pt.x() + dotR, pr.p.pt.y()));
                    p.drawLine(QPointF(pr.p.pt.x(), pr.p.pt.y() - dotR),
                               QPointF(pr.p.pt.x(), pr.p.pt.y() + dotR));
                    silhouetteRects.append(
                            QRectF(pr.p.pt.x() - dotR, pr.p.pt.y() - dotR, 2.0 * dotR, 2.0 * dotR));
                } else {
                    p.setPen(QPen(c.darker(145), qMax(0.8, 0.8 * renderScale)));
                    p.setBrush(c);
                    p.drawEllipse(pr.p.pt, dotR, dotR);
                    silhouetteRects.append(
                            QRectF(pr.p.pt.x() - dotR, pr.p.pt.y() - dotR, 2.0 * dotR, 2.0 * dotR));
                }
            }
        }
    }

    // Collect projected scene points (box corners + surface/scatter points) so Z/Y ticks and
    // axis titles clear the left/right data silhouettes (e.g. 3D bars on Z-min, sin(x)*cos(y) on Y).
    QVector<QPointF> silhouettePts;
    silhouettePts.reserve(8 + qMin(2500, grid.pts.size() + scatterPts.size()));
    for (int i = 0; i < 8; ++i)
        silhouettePts.append(boxCorners[i].pt);
    if (!grid.pts.isEmpty()) {
        const int gStep = qMax(1, grid.pts.size() / 2000);
        for (int gi = 0; gi < grid.pts.size(); gi += gStep) {
            const Qwt3D::Triple &pt3 = grid.pts.at(gi);
            if (!std::isfinite(pt3.x) || !std::isfinite(pt3.y) || !std::isfinite(pt3.z))
                continue;
            silhouettePts.append(projectWorld(pt3.x, pt3.y, pt3.z).pt);
        }
    }
    if (!scatterPts.isEmpty() && !isTrajectory) {
        const int sStep = qMax(1, scatterPts.size() / 1000);
        for (int si = 0; si < scatterPts.size(); si += sStep) {
            const Qwt3D::Triple &pt3 = scatterPts.at(si);
            silhouettePts.append(projectWorld(pt3.x, pt3.y, pt3.z).pt);
        }
    }
    auto bandSilhouetteBoundX = [&](double yTop, double yBot, bool findMax) -> double {
        const double pad = 6.0 * renderScale;
        const double bandTop = yTop - pad;
        const double bandBot = yBot + pad;
        double ext = findMax ? -1e18 : 1e18;
        auto upd = [&](double xv) { ext = findMax ? qMax(ext, xv) : qMin(ext, xv); };
        for (const QPointF &spPt : silhouettePts) {
            if (spPt.y() >= bandTop && spPt.y() <= bandBot)
                upd(spPt.x());
        }
        for (const QRectF &sr : silhouetteRects) {
            if (sr.bottom() >= bandTop && sr.top() <= bandBot)
                upd(findMax ? sr.right() : sr.left());
        }
        for (const QLineF &seg : silhouetteSegs) {
            const double syMin = qMin(seg.y1(), seg.y2());
            const double syMax = qMax(seg.y1(), seg.y2());
            if (syMax < bandTop || syMin > bandBot)
                continue;
            const double dy = seg.y2() - seg.y1();
            if (std::fabs(dy) < 1e-6) {
                upd(findMax ? qMax(seg.x1(), seg.x2()) : qMin(seg.x1(), seg.x2()));
            } else {
                const double tA = qBound(0.0, (bandTop - seg.y1()) / dy, 1.0);
                const double tB = qBound(0.0, (bandBot - seg.y1()) / dy, 1.0);
                upd(seg.x1() + tA * (seg.x2() - seg.x1()));
                upd(seg.x1() + tB * (seg.x2() - seg.x1()));
            }
        }
        return ext;
    };

    // Draw axis numeric ticks and labels cleanly
    p.setOpacity(coordStyle == Qwt3D::NOCOORD ? 0.0 : 1.0);
    p.setFont(numF);
    p.setPen(effNum);
    const ProjPt pX0 = projectWorld(cFrontL.x(), cFrontL.y(), zLo);
    const ProjPt pX1 = projectWorld(cFrontR.x(), cFrontR.y(), zLo);
    const double x0Left = qBound(2.0, pX0.pt.x() - 0.5 * xTickW0,
                                 qMax(2.0, double(w) - 2.0 - xTickW0));
    const double x0Top = qBound(4.0, pX0.pt.y() + xTickYOff,
                                qMax(4.0, double(h) - xTickH - 4.0));
    const double x1Left = qBound(2.0, pX1.pt.x() - 0.5 * xTickW1,
                                 qMax(2.0, double(w) - 2.0 - xTickW1));
    const double x1Top = qBound(4.0, pX1.pt.y() + xTickYOff,
                                qMax(4.0, double(h) - xTickH - 4.0));
    const QRectF rX0(x0Left, x0Top, xTickW0, xTickH);
    const QRectF rX1(x1Left, x1Top, xTickW1, xTickH);
    p.drawText(rX0, Qt::AlignCenter, xLoText);
    p.drawText(rX1, Qt::AlignCenter, xHiText);
    const QRectF rX0Tight(rX0.center().x() - 0.5 * (numFm.horizontalAdvance(xLoText) + 4.0 * renderScale),
                          rX0.top(), numFm.horizontalAdvance(xLoText) + 4.0 * renderScale, rX0.height());
    const QRectF rX1Tight(rX1.center().x() - 0.5 * (numFm.horizontalAdvance(xHiText) + 4.0 * renderScale),
                          rX1.top(), numFm.horizontalAdvance(xHiText) + 4.0 * renderScale, rX1.height());
    const ProjPt pZ0 = projectWorld(cLeft.x(), cLeft.y(), zLo);
    const ProjPt pZ1 = projectWorld(cLeft.x(), cLeft.y(), zHi);
    auto drawLeftZTick = [&](const QPointF &anchor, const QString &txt, double &outTop,
                             double &outRight) {
        outTop = qBound(4.0, anchor.y() - 10.0 * renderScale,
                        qMax(4.0, double(h) - 20.0 * renderScale - 4.0));
        const double silMin = bandSilhouetteBoundX(outTop, outTop + 20.0 * renderScale, false);
        outRight = anchor.x() - leftTickGap;
        if (silMin < 1e17)
            outRight = qMin(outRight, silMin - 6.0 * renderScale);
        const double minRight = 4.0 + qMax(16.0 * renderScale, numFm.horizontalAdvance(txt) + 2.0);
        outRight = qMax(minRight, outRight);
        const double zX = qMax(4.0, outRight - leftTickW);
        p.drawText(QRectF(zX, outTop, qMax(10.0, outRight - zX), 20.0 * renderScale),
                   Qt::AlignRight | Qt::AlignVCenter, txt);
    };
    double z0Top = 0.0, z0Right = 0.0, z1Top = 0.0, z1Right = 0.0;
    drawLeftZTick(pZ0.pt, zLoText, z0Top, z0Right);
    drawLeftZTick(pZ1.pt, zHiText, z1Top, z1Right);

    const double maxRightX = legendOn
            ? double(qMax(8, w - int(cbBarW) - qRound(cbTextW + 16.0 * renderScale)) - 8.0 * renderScale)
            : double(w - 6.0 * renderScale);
    const QPointF floorCenter = 0.25
            * (projectWorld(xLo, yLo, zLo).pt + projectWorld(xHi, yLo, zLo).pt
               + projectWorld(xHi, yHi, zLo).pt + projectWorld(xLo, yHi, zLo).pt);
    const ProjPt pY0 = projectWorld(cFrontR.x(), cFrontR.y(), zLo);
    const ProjPt pY1 = projectWorld(cRight.x(), cRight.y(), zLo);
    const QPointF yEdge = pY1.pt - pY0.pt;
    const double yEdgeLen = std::hypot(yEdge.x(), yEdge.y());
    QPointF yOutN = (yEdgeLen >= 1.0) ? QPointF(-yEdge.y() / yEdgeLen, yEdge.x() / yEdgeLen)
                                      : QPointF(0.85, 0.52);
    if (QPointF::dotProduct(yOutN, 0.5 * (pY0.pt + pY1.pt) - floorCenter) < 0.0)
        yOutN = -yOutN;

    auto drawOutwardYTick = [&](const QPointF &anchor, const QString &txt) -> QRectF {
        const double yTop = qBound(4.0, anchor.y() - 0.5 * yTickH, double(h) - yTickH - 4.0);
        const double silMaxX = bandSilhouetteBoundX(yTop, yTop + yTickH, true);
        double xLeft = (yOutN.x() >= 0.0) ? anchor.x() : (anchor.x() - yTickW);
        if (silMaxX > -1e17 && yOutN.x() >= -0.15)
            xLeft = qMax(xLeft, silMaxX + 8.0 * renderScale);
        const QRectF r(qBound(4.0, xLeft, qMax(4.0, maxRightX - yTickW)), yTop, yTickW, yTickH);
        p.drawText(r, (yOutN.x() >= 0.0 ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, txt);
        return r;
    };
    const QRectF rYLo = drawOutwardYTick(pY0.pt + 0.14 * yEdge + yOutN * (12.0 * renderScale),
                                         yLoText);
    const QRectF rYHi = drawOutwardYTick(pY1.pt + yOutN * (12.0 * renderScale), yHiText);
    auto tightYTickRect = [&](const QRectF &r, const QString &txt) -> QRectF {
        const double tw = qMin(r.width(), numFm.horizontalAdvance(txt) + 4.0 * renderScale);
        return (yOutN.x() >= 0.0) ? QRectF(r.left(), r.top(), tw, r.height())
                                  : QRectF(r.right() - tw, r.top(), tw, r.height());
    };
    const QRectF rYLoTight = tightYTickRect(rYLo, yLoText);
    const QRectF rYHiTight = tightYTickRect(rYHi, yHiText);

    p.setFont(lblF);
    p.setPen(effLbl);
    const double xTitleX = qBound(4.0, 0.5 * (pX0.pt.x() + pX1.pt.x()) - 0.5 * xTitleW,
                                  qMax(4.0, double(w) - xTitleW - 4.0));
    double xTitleY = 0.5 * (pX0.pt.y() + pX1.pt.y()) + 26.0 * renderScale;
    const double xTitleSpanW = qMin(xTitleW, lblFm.horizontalAdvance(xTitle) + 8.0 * renderScale);
    const double xTitleSpanL = xTitleX + 0.5 * xTitleW - 0.5 * xTitleSpanW - 4.0 * renderScale;
    const double xTitleSpanR = xTitleX + 0.5 * xTitleW + 0.5 * xTitleSpanW + 4.0 * renderScale;
    if (rX0Tight.right() >= xTitleSpanL && rX0Tight.left() <= xTitleSpanR)
        xTitleY = qMax(xTitleY, rX0Tight.bottom() + 4.0 * renderScale);
    if (rX1Tight.right() >= xTitleSpanL && rX1Tight.left() <= xTitleSpanR)
        xTitleY = qMax(xTitleY, rX1Tight.bottom() + 4.0 * renderScale);
    if (rYLoTight.right() >= xTitleSpanL && rYLoTight.left() <= xTitleSpanR
        && rYLoTight.bottom() >= xTitleY - 2.0 * renderScale) {
        xTitleY = qMax(xTitleY, rYLoTight.bottom() + 4.0 * renderScale);
    }
    xTitleY = qBound(4.0, xTitleY, qMax(4.0, double(h) - xTitleH - 4.0));
    p.drawText(QRectF(xTitleX, xTitleY, xTitleW, xTitleH), Qt::AlignCenter, xTitle);

    const QPointF yMidPt = 0.5 * (pY0.pt + pY1.pt)
            + yOutN * qMax(26.0 * renderScale, 14.0 * renderScale + 0.55 * yTickW);
    const double yTitlePrefTop = qBound(4.0, yMidPt.y() - 0.5 * yTitleH, double(h) - yTitleH - 4.0);
    const double yTitleVisW = qMin(yTitleW, lblFm.horizontalAdvance(yTitle) + 8.0 * renderScale);
    auto solveYTitleX = [&](double candTop, bool &outClean) -> double {
        double cx = (yOutN.x() >= 0.0) ? yMidPt.x() : (yMidPt.x() - yTitleW);
        if (yOutN.x() >= -0.15) {
            double clearX = bandSilhouetteBoundX(candTop, candTop + yTitleH, true);
            if (rYLoTight.bottom() >= candTop - 3.0 * renderScale
                && rYLoTight.top() <= candTop + yTitleH + 3.0 * renderScale)
                clearX = qMax(clearX, rYLoTight.right());
            if (rYHiTight.bottom() >= candTop - 3.0 * renderScale
                && rYHiTight.top() <= candTop + yTitleH + 3.0 * renderScale)
                clearX = qMax(clearX, rYHiTight.right());
            if (rX1Tight.bottom() >= candTop - 3.0 * renderScale
                && rX1Tight.top() <= candTop + yTitleH + 3.0 * renderScale)
                clearX = qMax(clearX, rX1Tight.right());
            if (clearX > -1e17)
                cx = qMax(cx, clearX + 8.0 * renderScale);
        }
        const double maxValidX = qMax(4.0, maxRightX - yTitleW);
        const double clampedX = qBound(4.0, cx, maxValidX);
        const QRectF visR = (yOutN.x() >= 0.0)
                ? QRectF(clampedX, candTop, yTitleVisW, yTitleH)
                : QRectF(clampedX + yTitleW - yTitleVisW, candTop, yTitleVisW, yTitleH);
        const QRectF padVis = visR.adjusted(-3.0 * renderScale, -2.0 * renderScale,
                                            3.0 * renderScale, 2.0 * renderScale);
        outClean = !padVis.intersects(rYLoTight) && !padVis.intersects(rYHiTight)
                && !padVis.intersects(rX1Tight);
        if (outClean && yOutN.x() >= -0.15) {
            const double silX = bandSilhouetteBoundX(candTop, candTop + yTitleH, true);
            if (silX > -1e17 && visR.left() < silX + 3.0 * renderScale)
                outClean = false;
        }
        return clampedX;
    };
    double yTitleTop = yTitlePrefTop;
    bool yTitleClean = false;
    double yTitleX = solveYTitleX(yTitleTop, yTitleClean);
    if (!yTitleClean) {
        const double cands[] = {
            0.5 * (rYLoTight.bottom() + rYHiTight.top() - yTitleH),
            rYHiTight.bottom() + 4.0 * renderScale,
            rYLoTight.top() - yTitleH - 4.0 * renderScale,
            rYLoTight.bottom() + 4.0 * renderScale,
            rYHiTight.top() - yTitleH - 4.0 * renderScale,
            yTitlePrefTop + 28.0 * renderScale,
            yTitlePrefTop - 28.0 * renderScale
        };
        for (double cTop : cands) {
            const double boundedTop = qBound(4.0, cTop, double(h) - yTitleH - 4.0);
            bool cClean = false;
            const double cX = solveYTitleX(boundedTop, cClean);
            if (cClean) {
                yTitleTop = boundedTop;
                yTitleX = cX;
                yTitleClean = true;
                break;
            }
        }
    }
    p.drawText(QRectF(yTitleX, yTitleTop, yTitleW, yTitleH),
               (yOutN.x() >= 0.0 ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, yTitle);
    const double zTitleY = qBound(4.0, 0.5 * (pZ0.pt.y() + pZ1.pt.y()) - 11.0 * renderScale,
                                  qMax(4.0, double(h) - 22.0 * renderScale - 4.0));
    double zTitleRight = 0.5 * (pZ0.pt.x() + pZ1.pt.x()) - 14.0 * renderScale;
    const double zTitleSilMin = bandSilhouetteBoundX(zTitleY, zTitleY + 22.0 * renderScale, false);
    if (zTitleSilMin < 1e17)
        zTitleRight = qMin(zTitleRight, zTitleSilMin - 8.0 * renderScale);
    if (z0Top + 20.0 * renderScale >= zTitleY - 2.0 && z0Top <= zTitleY + 24.0 * renderScale)
        zTitleRight = qMin(zTitleRight, z0Right - numFm.horizontalAdvance(zLoText) - 8.0 * renderScale);
    if (z1Top + 20.0 * renderScale >= zTitleY - 2.0 && z1Top <= zTitleY + 24.0 * renderScale)
        zTitleRight = qMin(zTitleRight, z1Right - numFm.horizontalAdvance(zHiText) - 8.0 * renderScale);
    zTitleRight = qMax(4.0 + zTitleW, zTitleRight);
    const double zTitleX = qMax(4.0, zTitleRight - zTitleW);
    p.drawText(QRectF(zTitleX, zTitleY, qMax(10.0, zTitleRight - zTitleX), 22.0 * renderScale),
               Qt::AlignRight | Qt::AlignVCenter, zTitle);

    p.setOpacity(1.0);
    if (legendOn) {
        p.setFont(numF);
        p.setPen(effNum);
        const QString hiText = zHiText;
        const QString loText = zLoText;
        const QFontMetricsF cbFm(numF);
        const double textW = qMax(
                54.0 * renderScale,
                qMax(cbFm.horizontalAdvance(hiText), cbFm.horizontalAdvance(loText))
                        + 4.0 * renderScale);
        const double rightMargin = 10.0 * renderScale;
        const int barW = qMax(14, qRound(16 * renderScale));
        const int barH = qMax(80, qRound(h * 0.44));
        const int barX = qMax(8, w - barW - qRound(textW + 6.0 * renderScale + rightMargin));
        const int barY = (h - barH) / 2;
        for (int py = 0; py < barH; ++py) {
            const double frac = 1.0 - double(py) / double(qMax(1, barH - 1));
            // An antialiased line would mix the colours of the bar with the background.
            p.fillRect(barX, barY + py, barW, 1, mapZColor(zLo + frac * (zHi - zLo)));
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(effAxes, qMax(1.0, renderScale)));
        p.drawRect(barX, barY, barW, barH);
        const double textH = qMax(18.0 * renderScale, cbFm.height() + 2.0 * renderScale);
        p.drawText(QRectF(barX + barW + 6 * renderScale, barY - 0.45 * textH, textW, textH),
                   Qt::AlignLeft | Qt::AlignVCenter, hiText);
        p.drawText(
                QRectF(barX + barW + 6 * renderScale, barY + barH - 0.55 * textH, textW, textH),
                Qt::AlignLeft | Qt::AlignVCenter, loText);
    }

    if (!title.trimmed().isEmpty()) {
        QFont tf = titleFnt;
        tf.setStyleStrategy(greyText);
        tf.setPointSizeF(qMax(11.0, (tf.pointSizeF() > 0 ? tf.pointSizeF() : 14.0) * renderScale));
        p.setFont(tf);
        p.setPen(titleCol.isValid() ? titleCol : QColor(Qt::black));
        p.drawText(QRectF(0, 6 * renderScale, w, 34 * renderScale), Qt::AlignCenter, title);
    }

    p.end();
    return im;
}
} // namespace

double Graph3D::exportDpi(int dpi) const
{
    const int propDpi = property("export_dpi").toInt();
    const int rawDpi = (dpi > 0) ? dpi : (propDpi >= 72 ? propDpi : 300);
    const double wanted = qBound(72, rawDpi, 600);
    const int maxDim = (sp && sp->width() > 0 && sp->height() > 0) ? qMax(sp->width(), sp->height())
                                                                   : 600;
    if (maxDim * wanted / 96.0 > 3200.0)
        return 96.0 * qMax(1.0, 3200.0 / double(maxDim));
    return wanted;
}

QString Graph3D::exportDpiNotice(int dpi) const
{
    const int real = qRound(exportDpi(dpi));
    if (dpi <= 0 || real == dpi)
        return QString();
    return tr("The 3D picture gets %1 dpi instead of %2 (3D graphs: 72 to 600 dpi, at most 3200 "
              "pixels on the longer side).")
            .arg(real)
            .arg(dpi);
}

QImage Graph3D::renderExportImage(int dpi)
{
    if (!sp)
        return QImage();
    if (sp->width() <= 0 || sp->height() <= 0)
        sp->resize(600, 480);

    const QSize origSize = sp->size();
    const double effDpi = exportDpi(dpi);
    const double renderScale = effDpi / 96.0;
    const QSize imageSize(qMax(100, qRound(origSize.width() * renderScale)),
                          qMax(100, qRound(origSize.height() * renderScale)));
    // On a scaled display the widget holds dpr pixels per unit of its size.
    const double dpr = sp->devicePixelRatioF();
    const QSize targetSize(qRound(imageSize.width() / dpr), qRound(imageSize.height() / dpr));

    const bool prevIgnoreFonts = ignoreFonts;
    const double origMeshLw = sp->meshLineWidth();
    const bool scaleScatterDots =
            (sp->plotStyle() == Qwt3D::USER && pointStyle == Dots && pointSize > 0.0);
    // Lines and the gaps between axis, numbers and title, which are in pixels as well
    auto scaleLinesAndGaps = [&](double factor) {
        sp->coordinates()->adjustNumbers(qRound(kNumbersDist * factor));
        sp->coordinates()->adjustLabels(qRound(labelsDist * factor));
        sp->coordinates()->setLineWidth(factor);
        sp->legend()->setLineWidth(factor);
        if (sp->plotStyle() == Qwt3D::USER && pointStyle == HairCross)
            sp->setPlotStyle(CrossHair(crossHairRad, crossHairLineWidth * factor, crossHairSmooth,
                                       crossHairBoxed));
    };
    ignoreFonts = true;
    if (!sp->context())
        (void)sp->grabFramebuffer();
    const QFont origNumFont = sp->coordinates()->axes[X1].numberFont();
    const QFont origTitleFont = titleFnt;
    const QFont origXFont = xAxisLabelFont();
    const QFont origYFont = yAxisLabelFont();
    const QFont origZFont = zAxisLabelFont();
    auto restoreExactFonts = [&]() {
        sp->coordinates()->setNumberFont(origNumFont);
        sp->legend()->setNumberFont(origNumFont);
        titleFnt = origTitleFont;
        sp->setTitleFont(titleFnt.family(), titleFnt.pointSize(), titleFnt.weight(),
                         titleFnt.italic());
        setXAxisLabelFont(origXFont);
        setYAxisLabelFont(origYFont);
        setZAxisLabelFont(origZFont);
    };

    if (targetSize != origSize) {
        sp->resize(targetSize);
        QResizeEvent rev(sp->size(), origSize);
        QCoreApplication::sendEvent(sp, &rev);
        (void)sp->grabFramebuffer();
        scaleFonts(renderScale); // drawn in pixels, whatever the display scale
        scaleLinesAndGaps(renderScale);
        if (origMeshLw > 0.0)
            sp->setMeshLineWidth(origMeshLw * renderScale);
        if (scaleScatterDots)
            sp->setPlotStyle(Dot(pointSize * renderScale, smooth));
    }

    sp->makeCurrent();
    glViewport(0, 0, sp->width(), sp->height());
    resetAxesLabels();
    sp->updateData();
    sp->update();
    glViewport(0, 0, sp->width(), sp->height());
    QImage im = sp->grabFramebuffer();

    if (targetSize != origSize) {
        if (origMeshLw > 0.0)
            sp->setMeshLineWidth(origMeshLw);
        if (scaleScatterDots)
            sp->setPlotStyle(Dot(pointSize, smooth));
        scaleLinesAndGaps(1.0);
        restoreExactFonts();
        sp->resize(origSize);
        QResizeEvent revBack(origSize, targetSize);
        QCoreApplication::sendEvent(sp, &revBack);
        sp->makeCurrent();
        glViewport(0, 0, origSize.width(), origSize.height());
        sp->updateData();
    }
    ignoreFonts = prevIgnoreFonts;

    if (!hasRendered3DForeground(im, bgCol)) {
        const QSize fbSize(qMax(320, imageSize.width()), qMax(240, imageSize.height()));
        im = renderFallback3DImage(
                fbSize, renderScale, sp, col_, d_matrix.data(), func, worksheet.data(),
                plotAssociation, style_, pointStyle, pointSize, d_base_zoom, alpha, bgCol, axesCol,
                meshCol, gridCol, numCol, labelsCol, titleCol, fromColor, toColor, titleFnt,
                normalizePlot3DFont(xAxisLabelFont(), 11), title, labels, scaleType, legendOn);
    }

    const int dpm = qRound(effDpi / 0.0254);
    im.setDevicePixelRatio(1.0);
    im.setDotsPerMeterX(dpm);
    im.setDotsPerMeterY(dpm);
    return im;
}

void Graph3D::exportToFile(const QString &fileName)
{
    QString err;
    if (!exportToFileChecked(fileName, &err))
        qWarning("Graph3D::exportToFile(%s) failed: %s", qPrintable(fileName), qPrintable(err));
}

bool Graph3D::exportToFileChecked(const QString &fileName, QString *errOut)
{
    if (fileName.isEmpty()) {
        setGraph3DExportError(errOut, tr("Please provide a valid file name!"));
        return false;
    }
    const QString ext = QFileInfo(fileName).suffix().toLower();
    if (ext == QLatin1String("pdf") || ext == QLatin1String("eps") || ext == QLatin1String("ps")
        || ext == QLatin1String("svg"))
        return exportVectorChecked(fileName, ext, errOut);
    if (ext == QLatin1String("emf")) {
#ifdef Q_OS_WIN
        if (!sp) {
            setGraph3DExportError(errOut, tr("The 3D plot is not initialized."));
            return false;
        }
        try {
            const QImage im = renderExportImage();
            if (im.isNull()) {
                setGraph3DExportError(errOut, tr("Could not render the 3D plot."));
                return false;
            }
            const OleRenderedGraph rendered = SciDAVisEmf::renderFromImage(im);
            if (rendered.emfBytes.isEmpty()) {
                setGraph3DExportError(errOut, tr("Could not create EMF data for the 3D plot."));
                return false;
            }
            QFile f(fileName);
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                setGraph3DExportError(errOut,
                                      tr("Could not open file %1 for writing: %2")
                                              .arg(QDir::toNativeSeparators(fileName), f.errorString()));
                return false;
            }
            if (f.write(rendered.emfBytes) != rendered.emfBytes.size()) {
                setGraph3DExportError(errOut,
                                      tr("Could not write file %1: %2")
                                              .arg(QDir::toNativeSeparators(fileName), f.errorString()));
                f.close();
                QFile::remove(fileName);
                return false;
            }
            f.close();
            return true;
        } catch (const std::exception &e) {
            setGraph3DExportError(errOut, QString::fromLocal8Bit(e.what()));
        } catch (...) {
            setGraph3DExportError(errOut, tr("Unknown error while exporting the 3D plot."));
        }
        return false;
#else
        setGraph3DExportError(errOut, tr("EMF export is only available on Windows."));
        return false;
#endif
    }
    return exportImageChecked(fileName, 100, false, errOut);
}

void Graph3D::exportPDF(const QString &fileName)
{
    exportVector(fileName, "PDF");
}

void Graph3D::exportVector(const QString &fileName, const QString &fileType)
{
    if (fileName.isEmpty()) {
        if (!isGraph3DNonInteractive(this))
            QMessageBox::critical(0, tr("Error"), tr("Please provide a valid file name!"));
        return;
    }
    // Never let an exception escape to the Qt event loop; callers that need the result
    // should use exportVectorChecked().
    QString err;
    if (!exportVectorChecked(fileName, fileType, &err))
        qWarning("Graph3D::exportVector(%s) failed: %s", qPrintable(fileName), qPrintable(err));
}

bool Graph3D::exportVectorChecked(const QString &fileName, QString *errOut)
{
    return exportVectorChecked(fileName, QFileInfo(fileName).suffix(), errOut);
}

bool Graph3D::exportVectorChecked(const QString &fileName, const QString &fileType,
                                  QString *errOut)
{
    if (fileName.isEmpty()) {
        setGraph3DExportError(errOut, tr("Please provide a valid file name!"));
        return false;
    }
    if (!sp) {
        setGraph3DExportError(errOut, tr("The 3D plot is not initialized."));
        return false;
    }
    try {
        return exportVectorImpl(fileName, fileType, errOut);
    } catch (const std::exception &e) {
        setGraph3DExportError(errOut, QString::fromLocal8Bit(e.what()));
    } catch (...) {
        setGraph3DExportError(errOut, tr("Unknown error while exporting the 3D plot."));
    }
    return false;
}

bool Graph3D::exportVectorImpl(const QString &fileName, const QString &fileType, QString *errOut)
{
    if (sp->width() <= 0 || sp->height() <= 0)
        sp->resize(600, 480);

    QString format = fileType.trimmed().toUpper();
    if (format.isEmpty() && fileName.endsWith(".pdf", Qt::CaseInsensitive))
        format = QStringLiteral("PDF");

    // Use upright high-DPI OpenGL + vector Arial PDF page composition instead of legacy gl2ps PDF
    // (which rotated 90 deg, dropped OpenGL Gouraud surface shading & colorbars, and corrupted UTF-8 Greek symbols).
    if (format == QLatin1String("PDF") || fileName.endsWith(".pdf", Qt::CaseInsensitive)) {
        constexpr int kPdfRenderDpi = 300;
        const QSize origSize = (sp->width() > 0 && sp->height() > 0) ? sp->size() : QSize(600, 480);
        const QString savedTitle = title;
        if (!savedTitle.isEmpty()) {
            title.clear();
            sp->setTitle(QString());
        }
        const QImage hiImg = renderExportImage(kPdfRenderDpi);
        if (!savedTitle.isEmpty()) {
            title = savedTitle;
            sp->setTitle(savedTitle);
        }

        if (hiImg.isNull()) {
            setGraph3DExportError(errOut, tr("Could not render the 3D plot."));
            return false;
        }

        const double pageW_pt = double(origSize.width()) * 72.0 / 96.0;
        const double pageH_pt = double(origSize.height()) * 72.0 / 96.0;
        QPdfWriter pdf(fileName);
        pdf.setCreator(QStringLiteral("ToriGraph"));
        pdf.setTitle(name());
        pdf.setResolution(kPdfRenderDpi);
        pdf.setPageSize(QPageSize(QSizeF(pageW_pt, pageH_pt), QPageSize::Point));
        pdf.setPageMargins(QMarginsF(0, 0, 0, 0));

        QPainter pdfPainter;
        if (!pdfPainter.begin(&pdf)) {
            setGraph3DExportError(errOut,
                                  tr("Could not open file %1 for writing.")
                                          .arg(QDir::toNativeSeparators(fileName)));
            return false;
        }
        pdfPainter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                                  | QPainter::SmoothPixmapTransform);
        const QRect pagePxRect(0, 0, pdf.width(), pdf.height());
        pdfPainter.fillRect(pagePxRect, bgCol.isValid() ? bgCol : QColor(Qt::white));
        pdfPainter.drawImage(pagePxRect, hiImg);
        if (!savedTitle.trimmed().isEmpty()) {
            QFont vecTitleFont = normalizePlot3DFont(titleFnt, 14);
            pdfPainter.setFont(vecTitleFont);
            pdfPainter.setPen(titleCol.isValid() ? titleCol : QColor(Qt::black));
            const QRect titleRect(0, qRound(0.02 * pagePxRect.height()), pagePxRect.width(),
                                  qRound(0.12 * pagePxRect.height()));
            pdfPainter.drawText(titleRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextSingleLine,
                                savedTitle);
        }
        const bool endOk = pdfPainter.end();
        const QFileInfo pdfInfo(fileName);
        if (!endOk || !pdfInfo.exists() || pdfInfo.size() <= 0) {
            setGraph3DExportError(errOut,
                                  tr("Could not write file %1.")
                                          .arg(QDir::toNativeSeparators(fileName)));
            return false;
        }
        if (!Plot::postProcessPdfCjkFonts(fileName, errOut))
            return false;
        return true;
    }

    if (!sp->context())
        (void)sp->grabFramebuffer();
    sp->makeCurrent();
    resetAxesLabels();
    sp->updateData();

    VectorWriter *gl2ps = (VectorWriter *)IO::outputHandler(format);
    if (gl2ps) {
        gl2ps->setTextMode(VectorWriter::NATIVE);
        // Upright like the other formats: "landscape" turns an EPS on its side, and cuts an SVG.
        gl2ps->setLandscape(VectorWriter::OFF);
    }
    const bool gl2psOk = IO::save(sp, fileName, format);
    if (format == QLatin1String("SVG") || fileName.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
        bool needSvgFallback = !gl2psOk;
        if (!needSvgFallback) {
            QFile checkFile(fileName);
            if (!checkFile.open(QIODevice::ReadOnly)) {
                needSvgFallback = true;
            } else {
                const QByteArray bytes = checkFile.readAll();
                if (bytes.size() <= 500 || bytes.contains('\xFF') || !bytes.contains("<svg") || !bytes.contains("<text"))
                    needSvgFallback = true;
            }
        }
        if (needSvgFallback) {
            // Fallback for software OpenGL environments (e.g. QT_OPENGL=software / RDP / CI)
            // where legacy GL2PS feedback buffers cannot read from opengl32sw.dll contexts.
            const QImage fbImg = renderExportImage(150);
            const int w = qMax(200, sp->width() > 0 ? sp->width() : fbImg.width());
            const int h = qMax(160, sp->height() > 0 ? sp->height() : fbImg.height());
            QByteArray pngBytes;
            if (!fbImg.isNull()) {
                QBuffer buf(&pngBytes);
                buf.open(QIODevice::WriteOnly);
                fbImg.save(&buf, "PNG");
            }
            const auto xmlEsc = [](const QString &s) {
                QString out = s;
                out.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
                out.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
                out.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
                out.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
                return out;
            };
            QString svg;
            svg.reserve(pngBytes.size() * 4 / 3 + 2048);
            svg += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
            svg += QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1\" height=\"%2\" viewBox=\"0 0 %1 %2\">\n")
                           .arg(w).arg(h);
            svg += QStringLiteral("  <rect width=\"100%\" height=\"100%\" fill=\"#ffffff\"/>\n");
            if (!pngBytes.isEmpty()) {
                svg += QStringLiteral("  <image x=\"0\" y=\"0\" width=\"%1\" height=\"%2\" href=\"data:image/png;base64,%3\"/>\n")
                               .arg(w).arg(h).arg(QString::fromLatin1(pngBytes.toBase64()));
            } else {
                svg += QStringLiteral("  <rect x=\"48\" y=\"36\" width=\"%1\" height=\"%2\" fill=\"none\" stroke=\"#222222\" stroke-width=\"1.2\"/>\n")
                               .arg(qMax(10, w - 96)).arg(qMax(10, h - 76));
            }
            const QString fontFam = xAxisLabelFont().family().trimmed().isEmpty()
                    ? QStringLiteral("Arial") : xAxisLabelFont().family();
            const QString textOpacity = !pngBytes.isEmpty()
                    ? QStringLiteral(" fill-opacity=\"0\"")
                    : QString();
            if (!title.trimmed().isEmpty()) {
                svg += QStringLiteral("  <text x=\"%1\" y=\"24\" text-anchor=\"middle\" font-family=\"%2\" font-size=\"14\" fill=\"#000000\"%3>%4</text>\n")
                               .arg(w / 2).arg(xmlEsc(fontFam)).arg(textOpacity).arg(xmlEsc(title));
            }
            const QString xLbl = labels.size() > 0 ? labels.at(0) : QStringLiteral("X");
            const QString yLbl = labels.size() > 1 ? labels.at(1) : QStringLiteral("Y");
            const QString zLbl = labels.size() > 2 ? labels.at(2) : QStringLiteral("Z");
            svg += QStringLiteral("  <text x=\"%1\" y=\"%2\" text-anchor=\"middle\" font-family=\"%3\" font-size=\"12\" fill=\"#000000\"%4>%5</text>\n")
                           .arg(w / 2).arg(h - 10).arg(xmlEsc(fontFam)).arg(textOpacity).arg(xmlEsc(xLbl));
            svg += QStringLiteral("  <text x=\"%1\" y=\"%2\" text-anchor=\"end\" font-family=\"%3\" font-size=\"12\" fill=\"#000000\"%4>%5</text>\n")
                           .arg(w - 10).arg(h - 28).arg(xmlEsc(fontFam)).arg(textOpacity).arg(xmlEsc(yLbl));
            svg += QStringLiteral("  <text x=\"16\" y=\"%1\" font-family=\"%2\" font-size=\"12\" fill=\"#000000\"%3>%4</text>\n")
                           .arg(h / 2).arg(xmlEsc(fontFam)).arg(textOpacity).arg(xmlEsc(zLbl));
            svg += QStringLiteral("</svg>\n");

            QFile outFile(fileName);
            if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                setGraph3DExportError(errOut,
                                      tr("Could not open file %1 for writing: %2")
                                              .arg(QDir::toNativeSeparators(fileName),
                                                   outFile.errorString()));
                return false;
            }
            const QByteArray svgBytes = svg.toUtf8();
            const bool svgWritten = (outFile.write(svgBytes) == svgBytes.size());
            const bool flushOk = outFile.flush();
            const QFile::FileError ferr = outFile.error();
            const QString ferrStr = outFile.errorString();
            outFile.close();
            if (!svgWritten || !flushOk || ferr != QFile::NoError) {
                setGraph3DExportError(
                        errOut,
                        ferrStr.isEmpty()
                                ? tr("Could not write file %1.")
                                          .arg(QDir::toNativeSeparators(fileName))
                                : tr("Could not write file %1: %2")
                                          .arg(QDir::toNativeSeparators(fileName), ferrStr));
                return false;
            }
            return true;
        }
    }
    if (!gl2psOk) {
        setGraph3DExportError(errOut, (fileType.isEmpty() ? format : fileType) + tr(" not supported"));
        return false;
    }
    return true;
}

void Graph3D::scheduleLiveFallbackRefresh()
{
    if (d_fallback_refresh_pending || !sp || !d_fallback_overlay)
        return;
    d_fallback_refresh_pending = true;
    QPointer<Graph3D> safeSelf(this);
    QTimer::singleShot(0, this, [safeSelf]() {
        if (safeSelf)
            safeSelf->refreshLiveFallbackOverlay();
    });
}

void Graph3D::refreshLiveFallbackOverlay()
{
    d_fallback_refresh_pending = false;
    if (!sp || !d_fallback_overlay)
        return;

    const bool hasPlotContent = (d_matrix != nullptr || func != nullptr || worksheet != nullptr);
    if (!hasPlotContent && !sp->isVisible() && !isVisible())
        return;

    QSize targetSz = sp->size();
    if ((targetSz.width() < 16 || targetSz.height() < 16) && widget())
        targetSz = widget()->size();
    if (targetSz.width() < 16 || targetSz.height() < 16)
        targetSz = QSize(qMax(64, width()), qMax(64, height()));
    if (targetSz.width() < 16 || targetSz.height() < 16) {
        d_fallback_overlay->hide();
        return;
    }

    bool liveOk = false;
    if (sp->isVisible() && sp->context() && sp->isValid()) {
        if (!d_gl_data_synced) {
            sp->makeCurrent();
            resetAxesLabels();
            sp->updateData();
            d_gl_data_synced = true;
            sp->update();
        }
        const QImage liveFb = sp->grabFramebuffer();
        liveOk = hasRendered3DForeground(liveFb, bgCol);
    }

    if (liveOk) {
        d_fallback_overlay->hide();
        return;
    }

    const QImage fbIm = renderFallback3DImage(
            targetSz, 1.0, sp, col_, d_matrix.data(), func, worksheet.data(), plotAssociation,
            style_, pointStyle, pointSize, d_base_zoom, alpha, bgCol, axesCol, meshCol, gridCol,
            numCol, labelsCol, titleCol, fromColor, toColor, titleFnt,
            normalizePlot3DFont(xAxisLabelFont(), 11), title, labels, scaleType, legendOn);
    if (!fbIm.isNull()) {
        d_fallback_overlay->setPixmap(QPixmap::fromImage(fbIm));
        d_fallback_overlay->setGeometry(QRect(QPoint(0, 0), targetSz));
        d_fallback_overlay->raise();
        d_fallback_overlay->show();
    }
}

bool Graph3D::eventFilter(QObject *object, QEvent *e)
{
    if (object == (QObject *)this->sp) {
        if (e->type() == QEvent::Show) {
            d_gl_data_synced = false;
            QPointer<SurfacePlot> safeSp(sp);
            QPointer<Graph3D> safeSelf(this);
            QTimer::singleShot(0, this, [safeSelf, safeSp]() {
                if (!safeSelf || !safeSp)
                    return;
                if (!safeSp->context())
                    (void)safeSp->grabFramebuffer();
                if (safeSp->context() && safeSp->isValid()) {
                    safeSp->makeCurrent();
                    safeSelf->resetAxesLabels();
                    safeSp->updateData();
                    safeSelf->d_gl_data_synced = true;
                    safeSp->update();
                }
                safeSelf->refreshLiveFallbackOverlay();
            });
        } else if (e->type() == QEvent::Paint) {
            if (!d_gl_data_synced && sp->context() && sp->isValid()) {
                sp->makeCurrent();
                resetAxesLabels();
                sp->updateData();
                d_gl_data_synced = true;
            }
            scheduleLiveFallbackRefresh();
        } else if (e->type() == QEvent::Resize) {
            if (d_fallback_overlay && d_fallback_overlay->isVisible())
                scheduleLiveFallbackRefresh();
        } else if (e->type() == QEvent::Hide) {
            d_gl_data_synced = false;
        }
        if (e->type() == QEvent::MouseButtonDblClick) {
            emit showOptionsDialog();
            return true;
        }
        if (e->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(e);
            if (me->button() == Qt::RightButton && me->modifiers() == Qt::NoModifier) {
                d_right_dragging = true;
                d_right_drag_moved = false;
                d_suppress_next_context_menu = false;
                d_right_drag_start_pos = me->pos();
                d_right_drag_last_pos = me->pos();
                if (sp->mouseEnabled())
                    return true;
            }
        } else if (e->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent *>(e);
            if (d_right_dragging && (me->buttons() & Qt::RightButton)) {
                if (!d_right_drag_moved
                    && (me->pos() - d_right_drag_start_pos).manhattanLength()
                            >= QApplication::startDragDistance()) {
                    d_right_drag_moved = true;
                }
                if (d_right_drag_moved && sp->mouseEnabled()) {
                    const QPoint diff = me->pos() - d_right_drag_last_pos;
                    const double w = qMax(1, sp->width());
                    const double h = qMax(1, sp->height());
                    const double relx = 2.0 * diff.x() / w;
                    const double rely = 2.0 * diff.y() / h;
                    sp->setViewportShift(sp->xViewportShift() + relx,
                                         sp->yViewportShift() - rely);
                    emit modified();
                }
                d_right_drag_last_pos = me->pos();
                if (d_right_drag_moved) {
                    me->accept();
                    return true;
                }
            }
        } else if (e->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent *>(e);
            if (me->button() == Qt::RightButton && d_right_dragging) {
                const bool dragged = d_right_drag_moved;
                d_right_dragging = false;
                d_right_drag_moved = false;
                if (dragged) {
                    d_suppress_next_context_menu = true;
                    me->accept();
                    return true;
                }
            }
        } else if (e->type() == QEvent::ContextMenu) {
            if (d_suppress_next_context_menu) {
                d_suppress_next_context_menu = false;
                e->accept();
                return true;
            }
        } else if (e->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(e);
            if (!sp->mouseEnabled()) {
                we->ignore();
                return true;
            }
            if (!(we->modifiers() & Qt::ShiftModifier)) {
                double deltaSteps = we->angleDelta().y() / 120.0;
                if (qFuzzyIsNull(deltaSteps) && !we->pixelDelta().isNull())
                    deltaSteps = we->pixelDelta().y() / 40.0;
                if (!qFuzzyIsNull(deltaSteps)) {
                    const double curZoom = sp->zoom();
                    const double base = (d_base_zoom > 0.0 && std::isfinite(d_base_zoom))
                            ? d_base_zoom
                            : 1.0;
                    const double minZoom = base * 0.02;
                    const double maxZoom = base * 50.0;
                    const double factor = std::exp(0.10 * deltaSteps);
                    sp->setZoom(qBound(minZoom, curZoom * factor, maxZoom));
                    we->accept();
                }
                return true;
            }
        }
    }
    return MyWidget::eventFilter(object, e);
}

void Graph3D::setPointOptions(double size, bool s)
{
    if (pointSize == size && smooth == s)
        return;

    pointSize = size;
    smooth = s;
}

double Graph3D::barsRadius()
{
    if (sp->plotStyle() == Qwt3D::USER && sp->plotStyle() != Qwt3D::POINTS)
        return barsRad;
    else
        return 0.0;
}

void Graph3D::setBarsRadius(double rad)
{
    if (barsRad == rad)
        return;

    barsRad = rad;
}

void Graph3D::updateBars(double rad)
{
    if (barsRad == rad)
        return;

    barsRad = rad;
    sp->setPlotStyle(Bar(barsRad));
    update();
}

void Graph3D::updatePoints(double size, bool sm)
{
    if (pointStyle == Dots && pointSize == size && smooth == sm)
        return;

    pointSize = size;
    smooth = sm;
    pointStyle = Dots;

    Dot d(pointSize, smooth);
    sp->setPlotStyle(d);

    update();
    emit modified();
    emit custom3DActions(this);
}

void Graph3D::updateCones(double rad, int quality)
{
    if (pointStyle == Cones && conesRad == rad && conesQuality == quality)
        return;

    conesRad = rad;
    conesQuality = quality;
    pointStyle = Cones;
    sp->setPlotStyle(Cone3D(conesRad, conesQuality));
    update();
    emit modified();
    emit custom3DActions(this);
}

void Graph3D::setConesOptions(double rad, int quality)
{
    conesRad = rad;
    conesQuality = quality;
}

void Graph3D::updateCross(double rad, double linewidth, bool smooth, bool boxed)
{
    if (pointStyle == HairCross && crossHairRad == rad && crossHairSmooth == smooth
        && crossHairBoxed == boxed && crossHairLineWidth == linewidth)
        return;

    crossHairRad = rad;
    crossHairLineWidth = linewidth;
    crossHairSmooth = smooth;
    crossHairBoxed = boxed;
    pointStyle = HairCross;

    sp->setPlotStyle(CrossHair(rad, linewidth, smooth, boxed));
    update();
    emit modified();
    emit custom3DActions(this);
}

void Graph3D::setCrossOptions(double rad, double linewidth, bool smooth, bool boxed)
{
    crossHairRad = rad;
    crossHairLineWidth = linewidth;
    crossHairSmooth = smooth;
    crossHairBoxed = boxed;
}

void Graph3D::setStyle(Qwt3D::COORDSTYLE coord, Qwt3D::FLOORSTYLE floor, Qwt3D::PLOTSTYLE plot,
                       Graph3D::PointStyle point)
{
    sp->setCoordinateStyle(coord);
    sp->setFloorStyle(floor);

    if (point == None)
        sp->setPlotStyle(plot);
    else if (point == VerticalBars)
        sp->setPlotStyle(Bar(barsRad));
    else if (point == Dots)
        sp->setPlotStyle(Dot(pointSize, smooth));
    else if (point == HairCross)
        sp->setPlotStyle(
                CrossHair(crossHairRad, crossHairLineWidth, crossHairSmooth, crossHairBoxed));
    else if (point == Cones)
        sp->setPlotStyle(Cone3D(conesRad, conesQuality));

    pointStyle = point;
    style_ = sp->plotStyle();
}

void Graph3D::customPlotStyle(int style)
{
    sp->makeCurrent();
    if (sp->plotStyle() == style)
        return;

    switch (style) {
    case WIREFRAME: {
        sp->setPlotStyle(WIREFRAME);
        style_ = WIREFRAME;
        setPointStyle(None);

        legendOn = false;
        sp->showColorLegend(legendOn);
        break;
    }

    case FILLED: {
        sp->setPlotStyle(FILLED);
        style_ = FILLED;
        setPointStyle(None);
        break;
    }

    case FILLEDMESH: {
        sp->setPlotStyle(FILLEDMESH);
        style_ = FILLEDMESH;
        setPointStyle(None);
        break;
    }

    case HIDDENLINE: {
        sp->setPlotStyle(HIDDENLINE);
        style_ = HIDDENLINE;
        setPointStyle(None);
        legendOn = false;
        sp->showColorLegend(legendOn);
        break;
    }

    case Qwt3D::POINTS: {
        pointSize = 0.5;
        smooth = true;
        setPointStyle(Dots);
        style_ = Qwt3D::USER;

        Dot d(pointSize, smooth);
        sp->setPlotStyle(d);
        break;
    }

    case Qwt3D::USER: {
        setPointStyle(VerticalBars);
        style_ = Qwt3D::USER;
        sp->setPlotStyle(Bar(barsRad));
        break;
    }
    }

    sp->updateData();
    sp->update();
}

void Graph3D::setStyle(const QStringList &st)
{
    if (st.size() > 1) {
        if (st[1] == "nocoord")
            sp->setCoordinateStyle(NOCOORD);
        else if (st[1] == "frame")
            sp->setCoordinateStyle(FRAME);
        else if (st[1] == "box")
            sp->setCoordinateStyle(BOX);
    }

    if (st.size() > 2) {
        if (st[2] == "nofloor")
            sp->setFloorStyle(NOFLOOR);
        else if (st[2] == "flooriso")
            sp->setFloorStyle(FLOORISO);
        else if (st[2] == "floordata")
            sp->setFloorStyle(FLOORDATA);
    }

    if (st.size() <= 3)
        return;

    // A plot whose data was too small to draw (fewer than two points) was set to NOPLOT while its
    // data was read, before this style line. Keep it empty and only remember the saved style in
    // style_ / pointStyle, so that resetNonEmptyStyle() draws it with that style once the data is
    // back; drawing it now would show an empty plot with a style (and enable the 3D toolbar).
    const bool emptyPlot = sp->plotStyle() == NOPLOT;
    Qwt3D::PLOTSTYLE named = NOPLOT; // NOPLOT here means "no style name recognised"
    if (st[3] == "filledmesh") {
        named = FILLEDMESH;
        if (!emptyPlot)
            sp->setPlotStyle(FILLEDMESH);
    } else if (st[3] == "filled") {
        named = FILLED;
        if (!emptyPlot)
            sp->setPlotStyle(FILLED);
    } else if (st[3] == "points") {
        if (st.size() > 4)
            pointSize = st[4].toDouble();

        smooth = (st.size() > 5 && st[5] == "1");

        named = USER;
        if (!emptyPlot)
            sp->setPlotStyle(Dot(pointSize, smooth));
        pointStyle = Dots;
    } else if (st[3] == "wireframe") {
        named = WIREFRAME;
        if (!emptyPlot)
            sp->setPlotStyle(WIREFRAME);
    } else if (st[3] == "hiddenline") {
        named = HIDDENLINE;
        if (!emptyPlot)
            sp->setPlotStyle(HIDDENLINE);
    } else if (st[3] == "bars") {
        if (st.size() > 4)
            barsRad = (st[4]).toDouble();
        named = USER;
        if (!emptyPlot)
            sp->setPlotStyle(Bar(barsRad));
        pointStyle = VerticalBars;
    } else if (st[3] == "cones") {
        if (st.size() > 4)
            conesRad = (st[4]).toDouble();
        if (st.size() > 5)
            conesQuality = (st[5]).toInt();

        named = USER;
        if (!emptyPlot)
            sp->setPlotStyle(Cone3D(conesRad, conesQuality));
        pointStyle = Cones;
    } else if (st[3] == "cross") {
        if (st.size() > 4)
            crossHairRad = (st[4]).toDouble();
        if (st.size() > 5)
            crossHairLineWidth = (st[5]).toDouble();

        crossHairSmooth = (st.size() > 6 && st[6] == "1");
        crossHairBoxed = (st.size() > 7 && st[7] == "1");

        named = USER;
        if (!emptyPlot)
            sp->setPlotStyle(CrossHair(crossHairRad, crossHairLineWidth, crossHairSmooth,
                                       crossHairBoxed));
        pointStyle = HairCross;
    }

    if (!emptyPlot)
        style_ = sp->plotStyle();
    else if (named != NOPLOT)
        style_ = named;
}

void Graph3D::setRotation(double xVal, double yVal, double zVal)
{
    sp->setRotation(xVal, yVal, zVal);
}

void Graph3D::setScale(double xVal, double yVal, double zVal)
{
    sp->setScale(xVal, yVal, zVal);
}

void Graph3D::setShift(double xVal, double yVal, double zVal)
{
    sp->setShift(xVal, yVal, zVal);
}

void Graph3D::setZoom(double val)
{
    if (!sp || !std::isfinite(val) || val <= 0.0)
        return;
    double base = d_base_zoom;
    if (!(base > 0.0) || !std::isfinite(base)) {
        const double d = (sp->box().maxVertex - sp->box().minVertex).length();
        base = (d > 0.0 && std::isfinite(d)) ? (d / sqrt(3.0)) : 1.0;
        d_base_zoom = base;
    }
    const double rawZoom = (base > 10.0 && val > 0.35 * base) ? val : (val * base);
    sp->setZoom(rawZoom);
}

void Graph3D::setRelativeZoom(double val)
{
    if (!sp || !std::isfinite(val) || val <= 0.0)
        return;
    if (!(d_base_zoom > 0.0) || !std::isfinite(d_base_zoom))
        updateBaseZoom();
    sp->setZoom(val * d_base_zoom);
}

void Graph3D::updateZoom(double val)
{
    if (!sp || !std::isfinite(val) || val <= 0.0)
        return;
    // The dialog shows and sends the zoom relative to the base zoom (zoom()), whatever its size.
    if (!(d_base_zoom > 0.0) || !std::isfinite(d_base_zoom))
        updateBaseZoom();
    const double rawZoom = val * d_base_zoom;
    if (std::fabs(sp->zoom() - rawZoom) <= 1e-9 * rawZoom)
        return;

    const bool nonInteractive = isGraph3DNonInteractive(this);
    if (!nonInteractive)
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    sp->makeCurrent();
    sp->setZoom(rawZoom);
    sp->updateData();
    sp->update();

    if (!nonInteractive)
        QApplication::restoreOverrideCursor();
}

void Graph3D::updateScaling(double xVal, double yVal, double zVal)
{
    if (sp->xScale() == xVal && sp->yScale() == yVal && sp->zScale() == zVal)
        return;

    const bool nonInteractive = isGraph3DNonInteractive(this);
    if (!nonInteractive)
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    sp->setScale(xVal, yVal, zVal);
    sp->updateData();
    sp->update();

    if (!nonInteractive)
        QApplication::restoreOverrideCursor();
}

Qwt3D::PLOTSTYLE Graph3D::plotStyle()
{
    return sp->plotStyle();
}

Qwt3D::FLOORSTYLE Graph3D::floorStyle()
{
    return sp->floorStyle();
}

Qwt3D::COORDSTYLE Graph3D::coordStyle()
{
    return sp->coordinates()->style();
}

QString Graph3D::formula()
{
    if (func)
        return func->function();
    else
        return plotAssociation;
}

QString Graph3D::saveToString(const QString &geometry)
{
    QString s = "<SurfacePlot>\n";
    s += QString(name()) + "\t";
    s += birthDate() + "\n";
    s += geometry;
    s += "SurfaceFunction\t";

    sp->makeCurrent();
    if (func)
        s += func->function() + "\t";
    else {
        s += plotAssociation;
        s += "\t";
    }

    double start, stop;
    // Axis ranges are saved in the shortest exact round-trip form (default is 6 digits).
    sp->coordinates()->axes[X1].limits(start, stop);
    s += QString::number(start, 'g', QLocale::FloatingPointShortest) + "\t";
    s += QString::number(stop, 'g', QLocale::FloatingPointShortest) + "\t";
    sp->coordinates()->axes[Y1].limits(start, stop);
    s += QString::number(start, 'g', QLocale::FloatingPointShortest) + "\t";
    s += QString::number(stop, 'g', QLocale::FloatingPointShortest) + "\t";
    sp->coordinates()->axes[Z1].limits(start, stop);
    s += QString::number(start, 'g', QLocale::FloatingPointShortest) + "\t";
    s += QString::number(stop, 'g', QLocale::FloatingPointShortest) + "\n";

    QString st;
    if (sp->coordinates()->style() == Qwt3D::NOCOORD)
        st = "nocoord";
    else if (sp->coordinates()->style() == Qwt3D::BOX)
        st = "box";
    else
        st = "frame";
    s += "Style\t" + st + "\t";

    switch (sp->floorStyle()) {
    case NOFLOOR:
        st = "nofloor";
        break;

    case FLOORISO:
        st = "flooriso";
        break;

    case FLOORDATA:
        st = "floordata";
        break;
    }
    s += st + "\t";

    // A plot emptied by degenerate data (fewer than two points, NOPLOT) keeps the style the user
    // chose in style_ / pointStyle and draws with it again once the data is back: save that
    // style, not NOPLOT (which has no name and used to leave the floor style in the field).
    Qwt3D::PLOTSTYLE savedStyle = sp->plotStyle();
    if (savedStyle == NOPLOT)
        savedStyle = (style_ == NOPLOT) ? FILLEDMESH : style_;
    st = "filledmesh"; // qwtplot3d's default, for anything without a name below
    switch (savedStyle) {
    case USER:
        if (pointStyle == VerticalBars)
            st = "bars\t" + QString::number(barsRad);
        else if (pointStyle == Dots) {
            st = "points\t" + QString::number(pointSize);
            st += "\t" + QString::number(smooth);
        } else if (pointStyle == Cones) {
            st = "cones\t" + QString::number(conesRad);
            st += "\t" + QString::number(conesQuality);
        } else if (pointStyle == HairCross) {
            st = "cross\t" + QString::number(crossHairRad);
            st += "\t" + QString::number(crossHairLineWidth);
            st += "\t" + QString::number(crossHairSmooth);
            st += "\t" + QString::number(crossHairBoxed);
        }
        break;

    case WIREFRAME:
        st = "wireframe";
        break;

    case HIDDENLINE:
        st = "hiddenline";
        break;

    case FILLED:
        st = "filled";
        break;

    case FILLEDMESH:
        st = "filledmesh";
        break;

    default:
        break;
    }
    s += st + "\n";

    s += "grids\t";
    s += QString::number(sp->coordinates()->grids()) + "\n";

    s += "title\t";
    s += escapeGraph3DText(title) + "\t";
    s += COLORNAME(titleCol) + "\t";
    s += titleFnt.family() + "\t";
    s += QString::number(titleFnt.pointSize()) + "\t";
    s += QString::number(titleFnt.weight()) + "\t";
    s += QString::number(titleFnt.italic()) + "\n";

    s += "colors\t";
    s += COLORNAME(meshCol) + "\t";
    s += COLORNAME(axesCol) + "\t";
    s += COLORNAME(numCol) + "\t";
    s += COLORNAME(labelsCol) + "\t";
    s += COLORNAME(bgCol) + "\t";
    s += COLORNAME(gridCol) + "\t";
    s += COLORNAME(fromColor) + "\t";
    s += COLORNAME(toColor) + "\t";
    s += QString::number(alpha) + "\t" + color_map + "\n";

    s += "axesLabels\t";
    QStringList escapedLabels;
    escapedLabels.reserve(labels.size());
    for (const QString &lbl : labels)
        escapedLabels << escapeGraph3DText(lbl);
    s += escapedLabels.join("\t") + "\n";

    s += "tics\t";
    QStringList tl = scaleTicks();
    s += tl.join("\t") + "\n";

    s += "tickLengths\t";
    tl = axisTickLengths();
    s += tl.join("\t") + "\n";

    s += "options\t";
    s += QString::number(legendOn) + "\t";
    s += QString::number(sp->resolution()) + "\t";
    s += QString::number(labelsDist) + "\n";

    s += "numbersFont\t";
    QFont fnt = sp->coordinates()->axes[X1].numberFont();
    s += fnt.family() + "\t";
    s += QString::number(fnt.pointSize()) + "\t";
    s += QString::number(fnt.weight()) + "\t";
    s += QString::number(fnt.italic()) + "\n";

    s += "xAxisLabelFont\t";
    fnt = sp->coordinates()->axes[X1].labelFont();
    s += fnt.family() + "\t";
    s += QString::number(fnt.pointSize()) + "\t";
    s += QString::number(fnt.weight()) + "\t";
    s += QString::number(fnt.italic()) + "\n";

    s += "yAxisLabelFont\t";
    fnt = sp->coordinates()->axes[Y1].labelFont();
    s += fnt.family() + "\t";
    s += QString::number(fnt.pointSize()) + "\t";
    s += QString::number(fnt.weight()) + "\t";
    s += QString::number(fnt.italic()) + "\n";

    s += "zAxisLabelFont\t";
    fnt = sp->coordinates()->axes[Z1].labelFont();
    s += fnt.family() + "\t";
    s += QString::number(fnt.pointSize()) + "\t";
    s += QString::number(fnt.weight()) + "\t";
    s += QString::number(fnt.italic()) + "\n";

    s += "rotation\t";
    s += QString::number(sp->xRotation()) + "\t";
    s += QString::number(sp->yRotation()) + "\t";
    s += QString::number(sp->zRotation()) + "\n";

    s += "zoom\t";
    s += QString::number(zoom()) + "\n";

    // 軸範囲と同じく最短の往復表記で書く（既定の 'g',6 だと 1.0192977 が 1.0193 に丸まる）。
    s += "scaling\t";
    s += QString::number(sp->xScale(), 'g', QLocale::FloatingPointShortest) + "\t";
    s += QString::number(sp->yScale(), 'g', QLocale::FloatingPointShortest) + "\t";
    s += QString::number(sp->zScale(), 'g', QLocale::FloatingPointShortest) + "\n";

    s += "shift\t";
    s += QString::number(sp->xShift()) + "\t";
    s += QString::number(sp->yShift()) + "\t";
    s += QString::number(sp->zShift()) + "\n";

    s += "LineWidth\t";
    s += QString::number(sp->meshLineWidth()) + "\n";
    s += "WindowLabel\t" + escapeGraph3DText(windowLabel()) + "\t"
            + QString::number(captionPolicy()) + "\n";
    // The second number: the zoom is meant for the size of the box in perspective (openSurfacePlot())
    s += "Orthogonal\t" + QString::number(sp->ortho()) + "\t1\n";
    if (scaleType.size() >= 3 && (scaleType[0] != 0 || scaleType[1] != 0 || scaleType[2] != 0)) {
        s += "ScaleTypes\t" + QString::number(scaleType[0]) + "\t"
                + QString::number(scaleType[1]) + "\t" + QString::number(scaleType[2]) + "\n";
    }
    if (d_userRange[0].set || d_userRange[1].set || d_userRange[2].set) {
        s += "UserRanges\t" + QString::number(d_userRange[0].set) + "\t"
                + QString::number(d_userRange[1].set) + "\t"
                + QString::number(d_userRange[2].set) + "\n";
    }
    if (!smoothMesh)
        s += "SmoothMesh\t0\n";
    if (sp->xViewportShift() != 0.0 || sp->yViewportShift() != 0.0) {
        s += "ViewportShift\t" + QString::number(sp->xViewportShift()) + "\t"
                + QString::number(sp->yViewportShift()) + "\n";
    }
    s += "</SurfacePlot>\n";
    return s;
}

void Graph3D::showColorLegend(bool show)
{
    if (legendOn == show)
        return;

    sp->makeCurrent();
    sp->showColorLegend(show);

    legendOn = show;
    sp->update();
    emit modified();
}

void Graph3D::setResolution(int r)
{
    if (sp->resolution() == r)
        return;

    sp->makeCurrent();
    sp->setResolution(r);
    sp->updateData();
    sp->update();
    emit modified();
}

void Graph3D::setTitle(const QStringList &lst)
{
    if (lst.size() < 2)
        return;

    title = unescapeGraph3DText(lst[1]);
    sp->setTitle(title);

    if (lst.size() >= 3) {
        titleCol = QColor(COLORVALUE(lst[2]));
        sp->setTitleColor(Qt2GL(titleCol));
    }

    if (lst.size() >= 7) {
        titleFnt = normalizePlot3DFont(
                QFont(lst[3], lst[4].toInt(), lst[5].toInt(), lst[6].toInt()), 14);
        sp->setTitleFont(titleFnt.family(), titleFnt.pointSize(), titleFnt.weight(),
                         titleFnt.italic());
    }
}

void Graph3D::setTitle(const QString &s, const QColor &color, const QFont &font)
{
    if (title != s) {
        title = s;
        sp->setTitle(title);
    }

    titleCol = color;
    sp->setTitleColor(Qt2GL(color));

    const QFont normFont = normalizePlot3DFont(font, 14);
    if (titleFnt != normFont) {
        titleFnt = normFont;
        sp->setTitleFont(titleFnt.family(), titleFnt.pointSize(), titleFnt.weight(),
                         titleFnt.italic());
    }
}

void Graph3D::updateTitle(const QString &s, const QColor &color, const QFont &font)
{
    if (title != s) {
        title = s;
        sp->setTitle(title);
    }

    titleCol = color;
    sp->setTitleColor(Qt2GL(color));

    const QFont normFont = normalizePlot3DFont(font, 14);
    if (titleFnt != normFont) {
        titleFnt = normFont;
        sp->setTitleFont(titleFnt.family(), titleFnt.pointSize(), titleFnt.weight(),
                         titleFnt.italic());
    }

    sp->makeCurrent();
    sp->update();
    emit modified();
}

void Graph3D::setTitleFont(const QFont &font)
{
    const QFont normFont = normalizePlot3DFont(font, 14);
    if (titleFnt != normFont) {
        titleFnt = normFont;
        sp->setTitleFont(titleFnt.family(), titleFnt.pointSize(), titleFnt.weight(),
                         titleFnt.italic());
    }
}

void Graph3D::setOptions(const QStringList &lst)
{
    if (lst.size() > 1) {
        legendOn = (lst[1].toInt() == 1);
        sp->showColorLegend(legendOn);
    }
    if (lst.size() > 2)
        sp->setResolution(qMax(1, lst[2].toInt()));
    if (lst.size() > 3)
        adjustLabels(lst[3].toInt());
}

void Graph3D::setOptions(bool legend, int r, int dist)
{
    sp->showColorLegend(legend);
    legendOn = legend;
    sp->setResolution(r);
    adjustLabels(dist);
}

Qwt3D::Triple **Graph3D::allocateData(int columns, int rows)
{
    Qwt3D::Triple **data = new Qwt3D::Triple *[columns];

    for (int i = 0; i < columns; ++i) {
        data[i] = new Qwt3D::Triple[rows];
    }
    return data;
}

void Graph3D::deleteData(Qwt3D::Triple **data, int columns)
{
    for (int i = 0; i < columns; i++) {
        delete[] data[i];
    }
    delete[] data;
}

QColor Graph3D::minDataColor()
{
    return fromColor;
}

QColor Graph3D::maxDataColor()
{
    return toColor;
}

void Graph3D::setDataColors(const QColor &cMin, const QColor &cMax)
{
    const double curAlpha = qBound(0.0, alpha, 1.0);
    if (cMin == fromColor && cMax == toColor && color_map.isEmpty() && d_applied_alpha == curAlpha)
        return;

    fromColor = cMin;
    toColor = cMax;
    color_map.clear();

    Qwt3D::ColorVector cv;

    int size = 255;
    double dsize = size;

    double r1 = cMax.red() / dsize;
    double r2 = cMin.red() / dsize;

    double stepR = (r1 - r2) / dsize;

    double g1 = cMax.green() / dsize;
    double g2 = cMin.green() / dsize;

    double stepG = (g1 - g2) / dsize;

    double b1 = cMax.blue() / dsize;
    double b2 = cMin.blue() / dsize;

    double stepB = (b1 - b2) / dsize;

    RGBA rgb;
    for (int i = 0; i < size; i++) {
        rgb.r = r1 - i * stepR;
        rgb.g = g1 - i * stepG;
        rgb.b = b1 - i * stepB;
        rgb.a = curAlpha;

        cv.push_back(rgb);
    }

    col_ = new StandardColor(sp);
    col_->setColorVector(cv);
    sp->setDataColor(col_);
    d_applied_alpha = curAlpha;
    sp->updateData();

    if (legendOn) {
        sp->showColorLegend(false);
        sp->showColorLegend(legendOn);
    }
}

void Graph3D::changeTransparency(double t)
{
    const double clamped = qBound(0.0, t, 1.0);
    if (alpha == clamped && d_applied_alpha == clamped)
        return;

    alpha = clamped;
    if (!sp)
        return;

    if (color_map.startsWith(QStringLiteral("preset:"))) {
        setDataColorMap(color_map);
        emit modified();
        return;
    }

    if (!sp->dataColor())
        return;

    Qwt3D::StandardColor *color = (StandardColor *)sp->dataColor();
    color->setAlpha(clamped);
    d_applied_alpha = clamped;

    sp->showColorLegend(legendOn);
    sp->updateData();
    sp->update();
    emit modified();
}

void Graph3D::setTransparency(double t)
{
    const double clamped = qBound(0.0, t, 1.0);
    if (alpha == clamped && d_applied_alpha == clamped)
        return;

    alpha = clamped;
    if (!sp)
        return;

    if (color_map.startsWith(QStringLiteral("preset:"))) {
        setDataColorMap(color_map);
        return;
    }

    if (!sp->dataColor())
        return;

    Qwt3D::StandardColor *color = (StandardColor *)sp->dataColor();
    color->setAlpha(clamped);
    d_applied_alpha = clamped;
}

void Graph3D::showWorksheet()
{
    if (worksheet)
        worksheet->showMaximized();
    else if (d_matrix)
        d_matrix->showMaximized();
}

void Graph3D::setSmoothMesh(bool smooth)
{
    if (smoothMesh == smooth)
        return;

    smoothMesh = smooth;
    sp->setSmoothMesh(smoothMesh);
    sp->coordinates()->setLineSmooth(smoothMesh);
    sp->updateData();
    sp->update();
}

QString Graph3D::saveAsTemplate(const QString &geometryInfo)
{
    QString s = saveToString(geometryInfo);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList lst = s.split("\n", Qt::SkipEmptyParts);
#else
    QStringList lst = s.split("\n", QString::SkipEmptyParts);
#endif
    for (QString &line : lst) {
        if (line.startsWith(QLatin1String("SurfaceFunction\t"))) {
            QStringList l = line.split("\t");
            if (l.size() > 1) {
                l[1] = QString();
                line = l.join("\t");
            }
            break;
        }
    }
    return lst.join("\n");
}

/*!
Turns 3D animation on or off
*/
void Graph3D::animate(bool on)
{
    if (on)
        d_timer->start(animation_redraw_wait); // Wait this many msecs before redraw
    else
        d_timer->stop();
}

void Graph3D::rotate()
{
    if (!sp)
        return;

    sp->setRotation(int(sp->xRotation() + 1) % 360, int(sp->yRotation() + 1) % 360,
                    int(sp->zRotation() + 1) % 360);
}

void Graph3D::setDataColorMap(const QString &fileName)
{
    if (fileName.startsWith(QStringLiteral("preset:"))) {
        QString spec = fileName.mid(7);
        bool rev = false;
        if (spec.endsWith(QStringLiteral(":rev"))) {
            rev = true;
            spec.chop(4);
        }
        setDataColorMapPreset(spec, rev);
        return;
    }

    const double curAlpha = qBound(0.0, alpha, 1.0);
    if (color_map == fileName && d_applied_alpha == curAlpha)
        return;

    ColorVector cv;
    if (!openColorMap(cv, fileName))
        return;

    color_map = fileName;

    col_ = new StandardColor(sp);
    col_->setColorVector(cv);

    sp->setDataColor(col_);
    d_applied_alpha = curAlpha;
    sp->updateData();
    if (legendOn) {
        sp->showColorLegend(false);
        sp->showColorLegend(true);
    } else {
        sp->showColorLegend(false);
    }
    sp->update();
}

void Graph3D::setDataColorMapPreset(const QString &presetName, bool reverse)
{
    if (!sp)
        return;

    const QString trimmed = presetName.trimmed();
    if (trimmed.isEmpty())
        return;

    bool isGray = false;
    const Spectrogram::ColorMapPreset preset = resolveGraph3DColorMapPreset(trimmed, &isGray);
    const QwtLinearColorMap cm = isGray
            ? (reverse ? QwtLinearColorMap(Qt::white, Qt::black)
                       : QwtLinearColorMap(Qt::black, Qt::white))
            : Spectrogram::presetColorMap(preset, reverse);

    const double curAlpha = qBound(0.0, alpha, 1.0);
    const QwtDoubleInterval unitInterval(0.0, 1.0);
    Qwt3D::ColorVector cv;
    cv.reserve(256);
    for (int i = 0; i < 256; ++i) {
        const double t = double(i) / 255.0;
        const QRgb qrgb = cm.rgb(unitInterval, t);
        RGBA rgba;
        rgba.r = qRed(qrgb) / 255.0;
        rgba.g = qGreen(qrgb) / 255.0;
        rgba.b = qBlue(qrgb) / 255.0;
        rgba.a = curAlpha;
        cv.push_back(rgba);
    }

    color_map = QStringLiteral("preset:%1%2")
                        .arg(trimmed, reverse ? QStringLiteral(":rev") : QString());
    col_ = new StandardColor(sp);
    col_->setColorVector(cv);
    sp->setDataColor(col_);
    d_applied_alpha = curAlpha;
    sp->updateData();
    if (legendOn) {
        sp->showColorLegend(false);
        sp->showColorLegend(true);
    } else {
        sp->showColorLegend(false);
    }
    sp->update();
}

bool Graph3D::openColorMap(ColorVector &cv, QString fname)
{
    if (fname.isEmpty())
        return false;

    QFile file(fname);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    RGBA rgb;
    cv.clear();
    const double curAlpha = qBound(0.0, alpha, 1.0);

    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty())
            continue;
        QTextStream lineStream(const_cast<QString *>(&line), QIODevice::ReadOnly);
        lineStream >> rgb.r >> rgb.g >> rgb.b;
        if (lineStream.status() != QTextStream::Ok)
            break;
        rgb.a = curAlpha;
        rgb.r /= 255;
        rgb.g /= 255;
        rgb.b /= 255;
        cv.push_back(rgb);
    }
    return !cv.empty();
}

void Graph3D::updateBaseZoom()
{
    double d = (sp->box().maxVertex - sp->box().minVertex).length();
    if (!(d > 0.0) || !std::isfinite(d))
        d = sqrt(3.0);
    d_base_zoom = d / sqrt(3.0);
}

//! Length of an axis for its scale; findBestLayout() leaves the scale of a flat one at 1.
static double spanOrOne(double span)
{
    return (span > 0.0 && std::isfinite(span)) ? span : 1.0;
}

Graph3D::BoxLayout Graph3D::boxLayout() const
{
    BoxLayout l;
    const Triple span = sp->box().maxVertex - sp->box().minVertex;
    l.side = Triple(spanOrOne(span.x) * sp->xScale(), spanOrOne(span.y) * sp->yScale(),
                    spanOrOne(span.z) * sp->zScale());
    // The ticks of X point along Y, those of Y and Z along X.
    const int axes[3] = { X1, Y1, Z1 };
    for (int i = 0; i < 3; ++i) {
        sp->coordinates()->axes[axes[i]].ticLength(l.major[i], l.minor[i]);
        const double scale = (i == 0) ? sp->yScale() : sp->xScale();
        l.major[i] *= scale;
        l.minor[i] *= scale;
    }
    l.zoom = (d_base_zoom > 0.0) ? sp->zoom() / d_base_zoom : 1.0;
    return l;
}

void Graph3D::setBoxLayout(const BoxLayout &l)
{
    const Triple span = sp->box().maxVertex - sp->box().minVertex;
    sp->setScale(l.side.x / spanOrOne(span.x), l.side.y / spanOrOne(span.y),
                 l.side.z / spanOrOne(span.z));
    for (int i = 0; i < 3; ++i) {
        const double scale = (i == 0) ? sp->yScale() : sp->xScale();
        updateTickLength(i, l.major[i] / scale, l.minor[i] / scale);
    }
    updateBaseZoom();
    sp->setZoom(l.zoom * d_base_zoom);
}

void Graph3D::findBestLayout()
{
    double start, end;
    sp->coordinates()->axes[X1].limits(start, end);
    const double dx = fabs(end - start);
    double xScale = (dx > 0.0 && std::isfinite(dx)) ? (1.0 / dx) : 1.0;

    sp->coordinates()->axes[Y1].limits(start, end);
    const double dy = fabs(end - start);
    double yScale = (dy > 0.0 && std::isfinite(dy)) ? (1.0 / dy) : 1.0;

    sp->coordinates()->axes[Z1].limits(start, end);
    const double dz = fabs(end - start);
    double zScale = (dz > 0.0 && std::isfinite(dz)) ? (1.0 / dz) : 1.0;

    updateBaseZoom();
    sp->setScale(xScale, yScale, zScale);
    sp->setZoom(d_base_zoom);

    double majl = 0.1 / yScale;
    updateTickLength(0, majl, 0.6 * majl);
    majl = 0.1 / xScale;
    updateTickLength(1, majl, 0.6 * majl);
    updateTickLength(2, majl, 0.6 * majl);
}

void Graph3D::copy(Graph3D *g)
{
    if (!g)
        return;

    Graph3D::PointStyle pt = g->pointType();
    if (g->plotStyle() == Qwt3D::USER) {
        switch (pt) {
        case Graph3D::None:
            break;

        case Graph3D::Dots:
            setPointOptions(g->pointsSize(), g->smoothPoints());
            break;

        case Graph3D::VerticalBars:
            setBarsRadius(g->barsRadius());
            break;

        case Graph3D::HairCross:
            setCrossOptions(g->crossHairRadius(), g->crossHairLinewidth(), g->smoothCrossHair(),
                            g->boxedCrossHair());
            break;

        case Graph3D::Cones:
            setConesOptions(g->coneRadius(), g->coneQuality());
            break;
        }
    }
    setStyle(g->coordStyle(), g->floorStyle(), g->plotStyle(), pt);
    setGrid(g->grids());
    setTitle(g->plotTitle(), g->titleColor(), g->titleFont());
    setTransparency(g->transparency());
    if (!g->colorMap().isEmpty())
        setDataColorMap(g->colorMap());
    else
        setDataColors(g->minDataColor(), g->maxDataColor());

    setColors(g->meshColor(), g->axesColor(), g->numColor(), g->labelColor(), g->bgColor(),
              g->gridColor());
    setAxesLabels(g->axesLabels());
    if (g->scaleType.size() >= 3) {
        QStringList st;
        st << QString::number(g->scaleType[0]) << QString::number(g->scaleType[1])
           << QString::number(g->scaleType[2]);
        setScaleTypes(st);
    }
    setTicks(g->scaleTicks());
    setTickLengths(g->axisTickLengths());
    setOptions(g->isLegendOn(), g->resolution(), g->labelsDistance());
    setNumbersFont(g->numbersFont());
    setXAxisLabelFont(g->xAxisLabelFont());
    setYAxisLabelFont(g->yAxisLabelFont());
    setZAxisLabelFont(g->zAxisLabelFont());
    setRotation(g->xRotation(), g->yRotation(), g->zRotation());
    // Take the source's base zoom and drawn zoom as they are: zoom() is relative to the base,
    // and setZoom() may read a large relative value as an absolute one.
    if (g->d_base_zoom > 0.0 && std::isfinite(g->d_base_zoom))
        d_base_zoom = g->d_base_zoom;
    if (g->sp && std::isfinite(g->sp->zoom()) && g->sp->zoom() > 0.0)
        sp->setZoom(g->sp->zoom());
    else
        setRelativeZoom(g->zoom());
    setScale(g->xScale(), g->yScale(), g->zScale());
    setShift(g->xShift(), g->yShift(), g->zShift());
    sp->setViewportShift(g->sp->xViewportShift(), g->sp->yViewportShift());
    setMeshLineWidth((int)g->meshLineWidth());
    setOrtho(g->isOrthogonal());
    setSmoothMesh(g->smoothMesh);
    std::copy(std::begin(g->d_userRange), std::end(g->d_userRange), std::begin(d_userRange));
    update();
    animate(g->isAnimated());
}

Graph3D::~Graph3D()
{
    if (func)
        delete func;

    delete sp;
}
