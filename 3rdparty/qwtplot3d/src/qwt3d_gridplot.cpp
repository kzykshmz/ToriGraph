#if defined(_MSC_VER) /* MSVC Compiler */
#pragma warning(disable : 4305)
#pragma warning(disable : 4786)
#endif

#include <cmath>
#include "qwt3d_surfaceplot.h"
#include "qwt3d_enrichment_std.h"

using namespace std;
using namespace Qwt3D;

void SurfacePlot::createDataG()
{
    beginClipping(false);
    createFloorData();
    endClipping();

    if (plotStyle() == NOPLOT)
        return;

    int i, j;
    RGBA col;
    int step = resolution();

    if (plotStyle() == Qwt3D::POINTS) {
        createPoints();
        return;
    } else if (plotStyle() == Qwt3D::USER) {
        if (userplotstyle_p)
            createEnrichment(*userplotstyle_p);
        return;
    }

    setDeviceLineWidth(meshLineWidth());

    GLStateBewarer sb(GL_POLYGON_OFFSET_FILL, true);
    setDevicePolygonOffset(polygonOffset(), 1.0);

    GLStateBewarer sb2(GL_LINE_SMOOTH, smoothDataMesh());
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // A surface follows the top and the bottom of the box where its values are outside; a curve in
    // space is cut there.
    const bool curve = isCurveG();
    const Triple lo = box().minVertex, hi = box().maxVertex;
    auto vertex = [&](int c, int r) {
        const double *v = actualDataG_->vertices[c][r];
        worldVertex(v[0], v[1], curve ? v[2] : qBound(lo.z, v[2], hi.z));
    };
    // A cell with a missing corner is a hole.
    auto isCell = [&](int c, int r) {
        return c >= 0 && r >= 0 && c + step < actualDataG_->columns()
                && r + step < actualDataG_->rows()
                && std::isfinite(actualDataG_->vertices[c][r][2]
                                 + actualDataG_->vertices[c + step][r][2]
                                 + actualDataG_->vertices[c][r + step][2]
                                 + actualDataG_->vertices[c + step][r + step][2]);
    };
    beginClipping(curve);

    int lastcol = actualDataG_->columns();
    int lastrow = actualDataG_->rows();

    if (plotStyle() != WIREFRAME) {
        glPolygonMode(GL_FRONT_AND_BACK, GL_QUADS);

        bool hl = (plotStyle() == HIDDENLINE);
        if (hl) {
            col = backgroundRGBAColor();
            glColor4d(col.r, col.g, col.b, col.a);
        }

        auto coloredVertex = [&](int c, int r) {
            setColorFromVertexG(c, r, hl);
            glNormal3dv(actualDataG_->normals[c][r]);
            vertex(c, r);
        };
        for (i = 0; i < lastcol - step; i += step) {
            for (j = 0; j < lastrow - step; j += step) {
                if (!isCell(i, j))
                    continue;
                if (!isCell(i, j - step)) {
                    glBegin(GL_TRIANGLE_STRIP);
                    coloredVertex(i, j);
                    coloredVertex(i + step, j);
                }
                coloredVertex(i, j + step);
                coloredVertex(i + step, j + step);
                if (!isCell(i, j + step))
                    glEnd();
            }
        }
    }

    if (plotStyle() == FILLEDMESH || plotStyle() == WIREFRAME || plotStyle() == HIDDENLINE) {
        glColor4d(meshColor().r, meshColor().g, meshColor().b, meshColor().a);

        // The lines from (i, j) to the next grid point that have a cell at least at one side
        auto lineU = [&](int c, int r) { return isCell(c, r) || isCell(c, r - step); };
        auto lineV = [&](int c, int r) { return isCell(c, r) || isCell(c - step, r); };
        for (i = 0; i < lastcol; i += step) {
            for (j = 0; j < lastrow; j += step) {
                if (!lineV(i, j))
                    continue;
                if (!lineV(i, j - step)) {
                    glBegin(GL_LINE_STRIP);
                    vertex(i, j);
                }
                vertex(i, j + step);
                if (!lineV(i, j + step))
                    glEnd();
            }
        }
        for (j = 0; j < lastrow; j += step) {
            for (i = 0; i < lastcol; i += step) {
                if (!lineU(i, j))
                    continue;
                if (!lineU(i - step, j)) {
                    glBegin(GL_LINE_STRIP);
                    vertex(i, j);
                }
                vertex(i + step, j);
                if (!lineU(i + step, j))
                    glEnd();
            }
        }
    }
    endClipping();
}

//! True for points in space (both rows are the same), false for a surface or a ribbon
bool SurfacePlot::isCurveG() const
{
    if (actualDataG_->rows() != 2)
        return false;
    for (int i = 0; i < actualDataG_->columns(); ++i) {
        for (int k = 0; k < 3; ++k) {
            if (actualDataG_->vertices[i][0][k] != actualDataG_->vertices[i][1][k])
                return false;
        }
    }
    return true;
}

//! Cuts what is drawn until endClipping() at the sides of the box, and with \a z at its top and
//! bottom, too, where the data exceed them.
void SurfacePlot::beginClipping(bool z) const
{
    const Triple lo = box().minVertex, hi = box().maxVertex;
    const Triple a = actualDataG_->hull().minVertex, b = actualDataG_->hull().maxVertex;
    const double from[3] = { lo.x, lo.y, lo.z }, to[3] = { hi.x, hi.y, hi.z };
    const double dataFrom[3] = { qMin(a.x, b.x), qMin(a.y, b.y), qMin(a.z, b.z) };
    const double dataTo[3] = { qMax(a.x, b.x), qMax(a.y, b.y), qMax(a.z, b.z) };
    auto half = [&](int axis) {
        return to[axis] > from[axis] ? 0.5 * (to[axis] - from[axis]) : 1.0;
    };
    // The vertices are relative to the centre of the box. In units of the box the numbers are near
    // 1 (OpenGL inverts the matrix in single precision).
    glPushMatrix();
    glScaled(half(0), half(1), half(2));
    for (int axis = 0; axis < (z ? 3 : 2); ++axis) {
        for (int side = 0; side < 2; ++side) {
            if (side == 0 ? dataFrom[axis] >= from[axis] : dataTo[axis] <= to[axis])
                continue;
            GLdouble plane[4] = { 0.0, 0.0, 0.0, 1.0 + 1e-5 };
            plane[axis] = side == 0 ? 1.0 : -1.0;
            glClipPlane(GL_CLIP_PLANE0 + 2 * axis + side, plane);
            glEnable(GL_CLIP_PLANE0 + 2 * axis + side);
        }
    }
    glPopMatrix();
}

void SurfacePlot::endClipping() const
{
    for (int i = 0; i < 6; ++i)
        glDisable(GL_CLIP_PLANE0 + i);
}

void SurfacePlot::setColorFromVertexG(int ix, int iy, bool skip)
{
    if (skip)
        return;

    RGBA col = (*datacolor_p)(actualDataG_->vertices[ix][iy][0], actualDataG_->vertices[ix][iy][1],
                              actualDataG_->vertices[ix][iy][2]);

    glColor4d(col.r, col.g, col.b, col.a);
}

void SurfacePlot::createNormalsG()
{
    if (!normals() || actualDataG_->empty())
        return;

    Arrow arrow;
    arrow.setQuality(normalQuality());

    Triple basev, topv, norm;

    int step = resolution();

    double diag = (actualDataG_->hull().maxVertex - actualDataG_->hull().minVertex).length()
            * normalLength();

    arrow.assign(*this);
    arrow.drawBegin();
    for (int i = 0; i <= actualDataG_->columns() - step; i += step) {
        for (int j = 0; j <= actualDataG_->rows() - step; j += step) {
            basev = Triple(actualDataG_->vertices[i][j][0], actualDataG_->vertices[i][j][1],
                           actualDataG_->vertices[i][j][2]);
            topv = Triple(actualDataG_->vertices[i][j][0] + actualDataG_->normals[i][j][0],
                          actualDataG_->vertices[i][j][1] + actualDataG_->normals[i][j][1],
                          actualDataG_->vertices[i][j][2] + actualDataG_->normals[i][j][2]);

            norm = topv - basev;
            norm.normalize();
            norm *= diag;

            arrow.setTop(basev + norm);
            arrow.setColor((*datacolor_p)(basev.x, basev.y, basev.z));
            arrow.draw(basev);
        }
    }
    arrow.drawEnd();
}

void SurfacePlot::readIn(GridData &gdata, Triple **data, unsigned int columns, unsigned int rows)
{
    gdata.setSize(columns, rows);

    ParallelEpiped range(Triple(DBL_MAX, DBL_MAX, DBL_MAX), Triple(-DBL_MAX, -DBL_MAX, -DBL_MAX));
    bool hasFiniteX = false;
    bool hasFiniteY = false;
    bool hasFiniteZ = false;

    /* fill out the vertex array for the mesh. */
    for (unsigned i = 0; i != columns; ++i) {
        for (unsigned j = 0; j != rows; ++j) {
            const double vx = data[i][j].x;
            const double vy = data[i][j].y;
            const double vz = data[i][j].z;
            gdata.vertices[i][j][0] = vx;
            gdata.vertices[i][j][1] = vy;
            gdata.vertices[i][j][2] = vz;

            if (std::isfinite(vx)) {
                if (vx > range.maxVertex.x)
                    range.maxVertex.x = vx;
                if (vx < range.minVertex.x)
                    range.minVertex.x = vx;
                hasFiniteX = true;
            }
            if (std::isfinite(vy)) {
                if (vy > range.maxVertex.y)
                    range.maxVertex.y = vy;
                if (vy < range.minVertex.y)
                    range.minVertex.y = vy;
                hasFiniteY = true;
            }
            if (std::isfinite(vz)) {
                if (vz > range.maxVertex.z)
                    range.maxVertex.z = vz;
                if (vz < range.minVertex.z)
                    range.minVertex.z = vz;
                hasFiniteZ = true;
            }
        }
    }
    if (!hasFiniteX) {
        range.minVertex.x = 0.0;
        range.maxVertex.x = 1.0;
    }
    if (!hasFiniteY) {
        range.minVertex.y = 0.0;
        range.maxVertex.y = 1.0;
    }
    if (!hasFiniteZ) {
        range.minVertex.z = 0.0;
        range.maxVertex.z = 1.0;
    }
    gdata.setHull(range);
}

void SurfacePlot::readIn(GridData &gdata, double **data, unsigned int columns, unsigned int rows,
                         double minx, double maxx, double miny, double maxy)
{
    gdata.setPeriodic(false, false);
    gdata.setSize(columns, rows);

    double dx = (gdata.columns() > 1) ? ((maxx - minx) / (gdata.columns() - 1)) : 0.0;
    double dy = (gdata.rows() > 1) ? ((maxy - miny) / (gdata.rows() - 1)) : 0.0;

    double tmin = DBL_MAX;
    double tmax = -DBL_MAX;
    bool hasFiniteZ = false;

    /* fill out the vertex array for the mesh. */
    for (unsigned i = 0; i != columns; ++i) {
        for (unsigned j = 0; j != rows; ++j) {
            gdata.vertices[i][j][0] = minx + i * dx;
            gdata.vertices[i][j][1] = miny + j * dy;
            const double v = data[i][j];
            gdata.vertices[i][j][2] = v;

            if (std::isfinite(v)) {
                if (v > tmax)
                    tmax = v;
                if (v < tmin)
                    tmin = v;
                hasFiniteZ = true;
            }
        }
    }
    if (!hasFiniteZ || tmin > tmax) {
        tmin = 0.0;
        tmax = 1.0;
    }

    const double hx0 = (columns > 0 && rows > 0 && std::isfinite(gdata.vertices[0][0][0]))
            ? gdata.vertices[0][0][0]
            : (std::isfinite(minx) ? minx : 0.0);
    const double hy0 = (columns > 0 && rows > 0 && std::isfinite(gdata.vertices[0][0][1]))
            ? gdata.vertices[0][0][1]
            : (std::isfinite(miny) ? miny : 0.0);
    const double hx1 = (columns > 0 && rows > 0
                        && std::isfinite(gdata.vertices[gdata.columns() - 1][gdata.rows() - 1][0]))
            ? gdata.vertices[gdata.columns() - 1][gdata.rows() - 1][0]
            : (std::isfinite(maxx) ? maxx : 1.0);
    const double hy1 = (columns > 0 && rows > 0
                        && std::isfinite(gdata.vertices[gdata.columns() - 1][gdata.rows() - 1][1]))
            ? gdata.vertices[gdata.columns() - 1][gdata.rows() - 1][1]
            : (std::isfinite(maxy) ? maxy : 1.0);

    ParallelEpiped hull = ParallelEpiped(Triple(hx0, hy0, tmin), Triple(hx1, hy1, tmax));

    gdata.setHull(hull);
}

void SurfacePlot::calcNormals(GridData &gdata)
{

    unsigned int rows = gdata.rows();
    unsigned int columns = gdata.columns();

    // normals

    Triple u, v, n; // for cross product

    for (unsigned i = 0; i != columns; ++i) {
        for (unsigned j = 0; j != rows; ++j) {
            n = Triple(0, 0, 0);

            if (i < columns - 1 && j < rows - 1) {
                /*	get two vectors to cross */
                u = Triple(gdata.vertices[i + 1][j][0] - gdata.vertices[i][j][0],
                           gdata.vertices[i + 1][j][1] - gdata.vertices[i][j][1],
                           gdata.vertices[i + 1][j][2] - gdata.vertices[i][j][2]);

                v = Triple(gdata.vertices[i][j + 1][0] - gdata.vertices[i][j][0],
                           gdata.vertices[i][j + 1][1] - gdata.vertices[i][j][1],
                           gdata.vertices[i][j + 1][2] - gdata.vertices[i][j][2]);
                /* get the normalized cross product */
                n += normalizedcross(u, v); // right hand system here !
            }

            if (i > 0 && j < rows - 1) {
                u = Triple(gdata.vertices[i][j + 1][0] - gdata.vertices[i][j][0],
                           gdata.vertices[i][j + 1][1] - gdata.vertices[i][j][1],
                           gdata.vertices[i][j + 1][2] - gdata.vertices[i][j][2]);
                v = Triple(gdata.vertices[i - 1][j][0] - gdata.vertices[i][j][0],
                           gdata.vertices[i - 1][j][1] - gdata.vertices[i][j][1],
                           gdata.vertices[i - 1][j][2] - gdata.vertices[i][j][2]);
                n += normalizedcross(u, v);
            }

            if (i > 0 && j > 0) {
                u = Triple(gdata.vertices[i - 1][j][0] - gdata.vertices[i][j][0],
                           gdata.vertices[i - 1][j][1] - gdata.vertices[i][j][1],
                           gdata.vertices[i - 1][j][2] - gdata.vertices[i][j][2]);

                v = Triple(gdata.vertices[i][j - 1][0] - gdata.vertices[i][j][0],
                           gdata.vertices[i][j - 1][1] - gdata.vertices[i][j][1],
                           gdata.vertices[i][j - 1][2] - gdata.vertices[i][j][2]);
                n += normalizedcross(u, v);
            }

            if (i < columns - 1 && j > 0) {
                u = Triple(gdata.vertices[i][j - 1][0] - gdata.vertices[i][j][0],
                           gdata.vertices[i][j - 1][1] - gdata.vertices[i][j][1],
                           gdata.vertices[i][j - 1][2] - gdata.vertices[i][j][2]);

                v = Triple(gdata.vertices[i + 1][j][0] - gdata.vertices[i][j][0],
                           gdata.vertices[i + 1][j][1] - gdata.vertices[i][j][1],
                           gdata.vertices[i + 1][j][2] - gdata.vertices[i][j][2]);
                n += normalizedcross(u, v);
            }
            n.normalize();

            gdata.normals[i][j][0] = n.x;
            gdata.normals[i][j][1] = n.y;
            gdata.normals[i][j][2] = n.z;
        }
    }
}

void SurfacePlot::sewPeriodic(GridData &gdata)
{
    // sewing

    Triple n;

    unsigned int columns = gdata.columns();
    unsigned int rows = gdata.rows();

    if (gdata.uperiodic()) {
        for (unsigned i = 0; i != columns; ++i) {
            n = Triple(gdata.normals[i][0][0] + gdata.normals[i][rows - 1][0],
                       gdata.normals[i][0][1] + gdata.normals[i][rows - 1][1],
                       gdata.normals[i][0][2] + gdata.normals[i][rows - 1][2]);

            n.normalize();
            gdata.normals[i][0][0] = gdata.normals[i][rows - 1][0] = n.x;
            gdata.normals[i][0][1] = gdata.normals[i][rows - 1][1] = n.y;
            gdata.normals[i][0][2] = gdata.normals[i][rows - 1][2] = n.z;
        }
    }
    if (gdata.vperiodic()) {
        for (unsigned j = 0; j != rows; ++j) {
            n = Triple(gdata.normals[0][j][0] + gdata.normals[columns - 1][j][0],
                       gdata.normals[0][j][1] + gdata.normals[columns - 1][j][1],
                       gdata.normals[0][j][2] + gdata.normals[columns - 1][j][2]);

            n.normalize();
            gdata.normals[0][j][0] = gdata.normals[columns - 1][j][0] = n.x;
            gdata.normals[0][j][1] = gdata.normals[columns - 1][j][1] = n.y;
            gdata.normals[0][j][2] = gdata.normals[columns - 1][j][2] = n.z;
        }
    }
}

/*!
        Convert user grid data to internal vertex structure.
        See also NativeReader::read() and Function::create()
*/
bool SurfacePlot::loadFromData(Triple **data, unsigned int columns, unsigned int rows,
                               bool uperiodic, bool vperiodic)
{
    actualDataC_->clear();
    actualData_p = actualDataG_;

    readIn(*actualDataG_, data, columns, rows);
    calcNormals(*actualDataG_);
    actualDataG_->setPeriodic(uperiodic, vperiodic);
    sewPeriodic(*actualDataG_);

    createCoordinateSystem(); // the colours and the size of the marks depend on it
    updateData();
    updateNormals();

    return true;
}

/*!
        Convert user grid data to internal vertex structure.
        See also NativeReader::read() and Function::create()
*/
bool SurfacePlot::loadFromData(double **data, unsigned int columns, unsigned int rows, double minx,
                               double maxx, double miny, double maxy)
{
    actualDataC_->clear();
    actualData_p = actualDataG_;

    actualDataG_->setPeriodic(false, false);
    actualDataG_->setSize(columns, rows);
    readIn(*actualDataG_, data, columns, rows, minx, maxx, miny, maxy);
    calcNormals(*actualDataG_);

    createCoordinateSystem(); // the colours and the size of the marks depend on it
    updateData();
    updateNormals();

    return true;
}

void SurfacePlot::createFloorDataG()
{
    switch (floorStyle()) {
    case FLOORDATA:
        Data2FloorG();
        break;
    case FLOORISO:
        Isolines2FloorG();
        break;
    default:
        break;
    }
}

void SurfacePlot::Data2FloorG()
{
    if (actualData_p->empty())
        return;

    int step = resolution();

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glPolygonMode(GL_FRONT_AND_BACK, GL_QUADS);

    const double zshift = box().minVertex.z;
    auto isCell = [&](int c, int r) {
        return r >= 0 && r + step < actualDataG_->rows()
                && std::isfinite(actualDataG_->vertices[c][r][2]
                                 + actualDataG_->vertices[c + step][r][2]
                                 + actualDataG_->vertices[c][r + step][2]
                                 + actualDataG_->vertices[c + step][r + step][2]);
    };
    auto vertex = [&](int c, int r) {
        setColorFromVertexG(c, r);
        worldVertex(actualDataG_->vertices[c][r][0], actualDataG_->vertices[c][r][1], zshift);
    };
    for (int i = 0; i < actualDataG_->columns() - step; i += step) {
        for (int j = 0; j < actualDataG_->rows() - step; j += step) {
            if (!isCell(i, j))
                continue;
            if (!isCell(i, j - step)) {
                glBegin(GL_TRIANGLE_STRIP);
                vertex(i, j);
                vertex(i + step, j);
            }
            vertex(i, j + step);
            vertex(i + step, j + step);
            if (!isCell(i, j + step))
                glEnd();
        }
    }
}

void SurfacePlot::Isolines2FloorG()
{
    if (isolines() <= 0 || actualData_p->empty())
        return;

    double count =
            (actualData_p->hull().maxVertex.z - actualData_p->hull().minVertex.z) / isolines();

    RGBA col;

    int step = resolution();

    const double zshift = box().minVertex.z;

    int cols = actualDataG_->columns();
    int rows = actualDataG_->rows();

    Triple t[4];
    vector<Triple> intersection;

    double lambda = 0;

    GLStateBewarer sb2(GL_LINE_SMOOTH, false);

    for (int k = 0; k != isolines(); ++k) {
        double val = actualData_p->hull().minVertex.z + k * count;

        for (int i = 0; i < cols - step; i += step) {
            for (int j = 0; j < rows - step; j += step) {
                t[0] = Triple(actualDataG_->vertices[i][j][0], actualDataG_->vertices[i][j][1],
                              actualDataG_->vertices[i][j][2]);

                col = (*datacolor_p)(t[0].x, t[0].y, t[0].z);
                glColor4d(col.r, col.g, col.b, col.a);
                //  			glColor4d(0,0,0,1);

                t[1] = Triple(actualDataG_->vertices[i + step][j][0],
                              actualDataG_->vertices[i + step][j][1],
                              actualDataG_->vertices[i + step][j][2]);
                t[2] = Triple(actualDataG_->vertices[i + step][j + step][0],
                              actualDataG_->vertices[i + step][j + step][1],
                              actualDataG_->vertices[i + step][j + step][2]);
                t[3] = Triple(actualDataG_->vertices[i][j + step][0],
                              actualDataG_->vertices[i][j + step][1],
                              actualDataG_->vertices[i][j + step][2]);

                if (!std::isfinite(t[0].z + t[1].z + t[2].z + t[3].z))
                    continue;

                double diff = 0;
                for (int m = 0; m != 4; ++m) {
                    int mm = (m + 1) % 4;
                    if ((val >= t[m].z && val <= t[mm].z) || (val >= t[mm].z && val <= t[m].z)) {
                        diff = t[mm].z - t[m].z;

                        if (isPracticallyZero(diff)) // degenerated
                        {
                            intersection.push_back(t[m]);
                            intersection.push_back(t[mm]);
                            continue;
                        }

                        lambda = (val - t[m].z) / diff;
                        intersection.push_back(Triple(t[m].x + lambda * (t[mm].x - t[m].x),
                                                      t[m].y + lambda * (t[mm].y - t[m].y), val));
                    }
                }

                if (!intersection.empty()) {
                    if (intersection.size() > 2) {
                        glBegin(GL_LINE_STRIP);
                        for (unsigned dd = 0; dd != intersection.size(); ++dd) {
                            worldVertex(intersection[dd].x, intersection[dd].y, zshift);
                        }
                        glEnd();
                        glBegin(GL_POINTS);
                        worldVertex(intersection[0].x, intersection[0].y, zshift);
                        glEnd();
                    } else if (intersection.size() == 2) {
                        glBegin(GL_LINES);
                        worldVertex(intersection[0].x, intersection[0].y, zshift);
                        worldVertex(intersection[1].x, intersection[1].y, zshift);

                        // small pixel gap problem (see OpenGL spec.)
                        worldVertex(intersection[1].x, intersection[1].y, zshift);
                        worldVertex(intersection[0].x, intersection[0].y, zshift);
                        glEnd();
                    }

                    intersection.clear();
                }
            }
        }
    }
}

/*
void SurfacePlot::calcLowResolution()
{
  if (!actualDataG_)
    return;

  int res = resolution();
  if (res == 1)
  {
    lowresData_p = *actualDataG_;
    return;
  }

  GridData const& src = *actualDataG_;
  result.clear();


}*/
