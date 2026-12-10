/***************************************************************************
    File                 : ImageMarker.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief, Knut Franke
    Email (use @ for *)  : ion_vasilief*yahoo.fr, knut.franke*gmx.de
    Description          : Draw images on a QwtPlot.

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

#include "ImageMarker.h"
#include <QBuffer>
#include <QByteArray>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QImageReader>

ImageMarker::ImageMarker(const QString &fn) : d_pos(QPoint(0, 0)), d_x_right(0), d_y_bottom(0)
{
    const QByteArray suffix = QFileInfo(fn).suffix().toLower().toLatin1();
    const QList<QByteArray> lst = QImageReader::supportedImageFormats();
    bool loaded = false;
    if (!suffix.isEmpty()) {
        for (int i = 0; i < (int)lst.count(); i++) {
            if (lst[i].toLower() == suffix) {
                loaded = d_pic.load(fn, lst[i].constData(), Qt::AutoColor);
                if (loaded) {
                    d_size = d_pic.size();
                    d_file_name = fn;
                }
                break;
            }
        }
    }
    if (!loaded && !fn.isEmpty()) {
        loaded = d_pic.load(fn);
        if (!loaded) {
            QImageReader reader(fn);
            reader.setDecideFormatFromContent(true);
            const QImage img = reader.read();
            if (!img.isNull()) {
                d_pic = QPixmap::fromImage(img);
                loaded = !d_pic.isNull();
            }
        }
        if (loaded) {
            d_size = d_pic.size();
            d_file_name = fn;
        }
    }
}

ImageMarker::ImageMarker(const QImage &img, const QString &fn)
    : d_pos(QPoint(0, 0)), d_file_name(fn), d_x_right(0), d_y_bottom(0)
{
    if (!img.isNull()) {
        d_pic = QPixmap::fromImage(img);
        d_size = d_pic.size();
    }
}

ImageMarker::ImageMarker(const QPixmap &pix, const QString &fn)
    : d_pos(QPoint(0, 0)), d_pic(pix), d_file_name(fn), d_x_right(0), d_y_bottom(0)
{
    if (!d_pic.isNull())
        d_size = d_pic.size();
}

QString ImageMarker::toPngBase64() const
{
    if (d_pic.isNull())
        return QString();
    QByteArray raw;
    QBuffer buf(&raw);
    if (!buf.open(QIODevice::WriteOnly))
        return QString();
    const QImage img = d_pic.toImage();
    if (img.isNull() || !img.save(&buf, "PNG"))
        return QString();
    return QString::fromLatin1(raw.toBase64());
}

bool ImageMarker::loadFromPngBase64(const QString &encoded)
{
    QString payload = encoded.trimmed();
    if (payload.isEmpty())
        return false;
    const QString prefix = QStringLiteral("data:image/png;base64,");
    if (payload.startsWith(prefix, Qt::CaseInsensitive)) {
        payload = payload.mid(prefix.size());
    } else {
        const int comma = payload.indexOf(QLatin1String(";base64,"));
        if (comma >= 0)
            payload = payload.mid(comma + 8);
    }
    const QByteArray raw = QByteArray::fromBase64(payload.toLatin1());
    if (raw.isEmpty())
        return false;
    QImage img = QImage::fromData(raw, "PNG");
    if (img.isNull())
        img = QImage::fromData(raw);
    if (img.isNull())
        return false;
    d_pic = QPixmap::fromImage(img);
    d_size = d_pic.size();
    return !d_pic.isNull();
}

void ImageMarker::draw(QPainter *p, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                       const QRect &) const
{
    const int x0 = xMap.transform(xValue());
    const int y0 = yMap.transform(yValue());
    const int x1 = xMap.transform(d_x_right);
    const int y1 = yMap.transform(d_y_bottom);

    p->drawPixmap(QRect(qMin(x0, x1), qMin(y0, y1), abs(x1 - x0), abs(y1 - y0)), d_pic);
}

void ImageMarker::setSize(const QSize &size)
{
    d_size = size;
    updateBoundingRect();
}

void ImageMarker::setOrigin(const QPoint &p)
{
    d_pos = p;

    if (!plot())
        return;

    setXValue(plot()->invTransform(xAxis(), p.x()));
    setYValue(plot()->invTransform(yAxis(), p.y()));

    d_size = size();
    updateBoundingRect();
}

void ImageMarker::setRect(int x, int y, int w, int h)
{
    if (d_pos == QPoint(x, y) && d_size == QSize(w, h))
        return;

    d_pos = QPoint(x, y);
    d_size = QSize(w, h);
    updateBoundingRect();
}

void ImageMarker::setBoundingRect(double left, double top, double right, double bottom)
{
    if (xValue() == left && yValue() == top && d_x_right == right && d_y_bottom == bottom)
        return;

    setXValue(left);
    setYValue(top);
    d_x_right = right;
    d_y_bottom = bottom;

    if (!plot())
        return;

    plot()->updateLayout();

    QRect r = this->rect();
    d_pos = r.topLeft();
    d_size = r.size();
}

void ImageMarker::updateBoundingRect()
{
    if (!plot())
        return;

    setXValue(plot()->invTransform(xAxis(), d_pos.x()));
    d_x_right = plot()->invTransform(xAxis(), d_pos.x() + d_size.width());

    setYValue(plot()->invTransform(yAxis(), d_pos.y()));
    d_y_bottom = plot()->invTransform(yAxis(), d_pos.y() + d_size.height());
}

void ImageMarker::refreshPixelCache()
{
    if (!plot())
        return;
    const QRect r = rect();
    d_pos = r.topLeft();
    d_size = r.size();
}

QwtDoubleRect ImageMarker::boundingRect() const
{
    return QwtDoubleRect(xValue(), yValue(), qAbs(d_x_right - xValue()),
                         qAbs(d_y_bottom - yValue()));
}

QRect ImageMarker::rect() const
{
    const QwtScaleMap &xMap = plot()->canvasMap(xAxis());
    const QwtScaleMap &yMap = plot()->canvasMap(yAxis());

    const int x0 = xMap.transform(xValue());
    const int y0 = yMap.transform(yValue());
    const int x1 = xMap.transform(d_x_right);
    const int y1 = yMap.transform(d_y_bottom);

    return QRect(qMin(x0, x1), qMin(y0, y1), abs(x1 - x0), abs(y1 - y0));
}
