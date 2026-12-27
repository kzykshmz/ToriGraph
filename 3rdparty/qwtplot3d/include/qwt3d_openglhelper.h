#ifndef __openglhelper__
#define __openglhelper__

#include "qglobal.h"

#ifdef __APPLE__
#include <OpenGL/glu.h>
#else
#ifdef Q_OS_WIN
#include "windows.h"
#endif
#include <GL/glu.h>
#endif

namespace Qwt3D {

#ifndef QWT3D_NOT_FOR_DOXYGEN

class GLStateBewarer
{
public:
    GLStateBewarer(GLenum what, bool on, bool persist = false)
    {
        state_ = what;
        stateval_ = glIsEnabled(what);
        if (on)
            turnOn(persist);
        else
            turnOff(persist);
    }

    ~GLStateBewarer()
    {
        if (stateval_)
            glEnable(state_);
        else
            glDisable(state_);
    }

    void turnOn(bool persist = false)
    {
        glEnable(state_);
        if (persist)
            stateval_ = true;
    }

    void turnOff(bool persist = false)
    {
        glDisable(state_);
        if (persist)
            stateval_ = false;
    }

private:
    GLenum state_;
    bool stateval_;
};

//! The point of the data (the centre of the box) that the vertices given to OpenGL are relative to.
/**
        OpenGL calculates in single precision: without it 2460000.1 and 2460000.2 were one point.
*/
inline double vertexOrigin[3] = { 0.0, 0.0, 0.0 };

//! Sets vertexOrigin for its own life time
class VertexOriginSetter
{
public:
    VertexOriginSetter(double x, double y, double z)
        : old_{ vertexOrigin[0], vertexOrigin[1], vertexOrigin[2] }
    {
        set(x, y, z);
    }
    ~VertexOriginSetter() { set(old_[0], old_[1], old_[2]); }
    VertexOriginSetter(const VertexOriginSetter &) = delete;
    VertexOriginSetter &operator=(const VertexOriginSetter &) = delete;

private:
    static void set(double x, double y, double z)
    {
        vertexOrigin[0] = x;
        vertexOrigin[1] = y;
        vertexOrigin[2] = z;
    }
    double old_[3];
};

inline void worldVertex(double x, double y, double z)
{
    glVertex3d(x - vertexOrigin[0], y - vertexOrigin[1], z - vertexOrigin[2]);
}

inline void worldVertexv(const double *v)
{
    worldVertex(v[0], v[1], v[2]);
}

inline void worldRasterPos(double x, double y, double z)
{
    glRasterPos3d(x - vertexOrigin[0], y - vertexOrigin[1], z - vertexOrigin[2]);
}

inline void worldTranslate(double x, double y, double z)
{
    glTranslated(x - vertexOrigin[0], y - vertexOrigin[1], z - vertexOrigin[2]);
}

inline const GLubyte *gl_error()
{
    GLenum errcode;
    const GLubyte *err = 0;

    if ((errcode = glGetError()) != GL_NO_ERROR) {
        err = gluErrorString(errcode);
    }
    return err;
}

inline void SaveGlDeleteLists(GLuint &lstidx, GLsizei range)
{
    if (glIsList(lstidx))
        glDeleteLists(lstidx, range);
    lstidx = 0;
}

//! get OpenGL transformation matrices
/**
        Don't rely on (use) this in display lists !
        \param modelMatrix should be a GLdouble[16]
        \param projMatrix should be a GLdouble[16]
        \param viewport should be a GLint[4]
*/
inline void getMatrices(GLdouble *modelMatrix, GLdouble *projMatrix, GLint *viewport)
{
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetDoublev(GL_MODELVIEW_MATRIX, modelMatrix);
    glGetDoublev(GL_PROJECTION_MATRIX, projMatrix);
}

//! simplified glut routine (glUnProject): windows coordinates_p --> object coordinates_p
/**
        Don't rely on (use) this in display lists !
*/
inline bool ViewPort2World(double &objx, double &objy, double &objz, double winx, double winy,
                           double winz)
{
    GLdouble modelMatrix[16];
    GLdouble projMatrix[16];
    GLint viewport[4];

    getMatrices(modelMatrix, projMatrix, viewport);
    int res =
            gluUnProject(winx, winy, winz, modelMatrix, projMatrix, viewport, &objx, &objy, &objz);
    objx += vertexOrigin[0];
    objy += vertexOrigin[1];
    objz += vertexOrigin[2];

    return (res == GL_FALSE) ? false : true;
}

//! simplified glut routine (glProject): object coordinates_p --> windows coordinates_p
/**
        Don't rely on (use) this in display lists !
*/
inline bool World2ViewPort(double &winx, double &winy, double &winz, double objx, double objy,
                           double objz)
{
    GLdouble modelMatrix[16];
    GLdouble projMatrix[16];
    GLint viewport[4];

    getMatrices(modelMatrix, projMatrix, viewport);
    int res = gluProject(objx - vertexOrigin[0], objy - vertexOrigin[1], objz - vertexOrigin[2],
                         modelMatrix, projMatrix, viewport, &winx, &winy, &winz);

    return (res == GL_FALSE) ? false : true;
}

#endif // QWT3D_NOT_FOR_DOXYGEN

} // ns

#endif
