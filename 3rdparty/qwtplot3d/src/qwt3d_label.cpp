#include <QByteArray>
#include <qbitmap.h>
#include "qwt3d_label.h"

using namespace Qwt3D;

bool Label::devicefonts_ = false;

Label::Label()
{
    init();
}

Label::Label(const QString &family, int pointSize, int weight, bool italic)
{
    init(family, pointSize, weight, italic);
}

void Label::init(const QString &family, int pointSize, int weight, bool italic)
{
    init();
    const QString resolvedFamily =
            family.trimmed().isEmpty() ? QStringLiteral("Arial") : family.trimmed();
    const int resolvedSize = (pointSize > 0) ? pointSize : 12;
    font_ = QFont(resolvedFamily, resolvedSize, weight, italic);
}

void Label::init()
{
    beg_ = Triple(0.0, 0.0, 0.0);
    end_ = beg_;
    pos_ = beg_;
    setColor(0, 0, 0);
    pm_ = QPixmap(0, 0);
    font_ = QFont(QStringLiteral("Arial"), 12);
    anchor_ = BottomLeft;
    gap_ = 0;
    flagforupdate_ = true;
}

void Label::useDeviceFonts(bool val)
{
    devicefonts_ = val;
}

void Label::setFont(const QString &family, int pointSize, int weight, bool italic)
{
    const QString resolvedFamily =
            family.trimmed().isEmpty() ? QStringLiteral("Arial") : family.trimmed();
    const int resolvedSize = (pointSize > 0) ? pointSize : 12;
    font_ = QFont(resolvedFamily, resolvedSize, weight, italic);
    flagforupdate_ = true;
}

void Label::setString(QString const &s)
{
    text_ = s;
    flagforupdate_ = true;
}

void Label::setColor(double r, double g, double b, double a)
{
    Drawable::setColor(r, g, b, a);
    flagforupdate_ = true;
}

void Label::setColor(Qwt3D::RGBA rgba)
{
    Drawable::setColor(rgba);
    flagforupdate_ = true;
}

/**
example:

\verbatim

   Anchor TopCenter (*)  resp. BottomRight(X)

   +----*----+
   |  Pixmap |
   +---------X

\endverbatim
*/
void Label::setPosition(Triple pos, ANCHOR a)
{
    anchor_ = a;
    pos_ = pos;
}

void Label::setRelPosition(Tuple rpos, ANCHOR a)
{
    double ot = 0.99;

    getMatrices(modelMatrix, projMatrix, viewport);
    beg_ = relativePosition(Triple(rpos.x, rpos.y, ot));
    setPosition(beg_, a);
}

void Label::update()
{
    QPainter p;
    QFontMetrics fm(font_);

    QFontInfo info(font_);

    QRect r = QRect(
            QPoint(0, 0),
            fm.size(Qwt3D::SingleLine, text_)); // fm.boundingRect(text_)  misbehaviour under linux;

    r.translate(0, -r.top());

    pm_ = QPixmap(r.width(), r.bottom());

    if (pm_.isNull()) // else crash under linux
    {
        r = QRect(QPoint(0, 0),
                  fm.size(Qwt3D::SingleLine, QString(" "))); // draw empty space else //todo
        r.translate(0, -r.top());
        pm_ = QPixmap(r.width(), r.bottom());
    }

    pm_.fill(Qt::transparent); // a new pixmap has random content
    p.begin(&pm_);
    p.setFont(font_);
    p.setPen(Qt::SolidLine);
    p.setPen(GL2Qt(color.r, color.g, color.b));

    p.drawText(0, r.height() - fm.descent() - 1, text_);
    p.end();
    buf_ = pm_.toImage();
    tex_ = buf_.mirrored().convertToFormat(QImage::Format_RGBA8888); // the bytes OpenGL expects
}

/**
Adds an additional shift to the anchor point. This happens in a more or less intelligent manner
depending on the nature of the anchor:
\verbatim
anchor type         shift

left aligned         -->
right aligned        <--
top aligned          top-down
bottom aligned       bottom-up
\endverbatim
The unit is user space dependend (one pixel on screen - play around to get satisfying results)
*/
void Label::adjust(int gap)
{
    gap_ = gap;
}

void Label::convert2screen()
{
    Triple start = World2ViewPort(pos_);

    switch (anchor_) {
    case BottomLeft:
        beg_ = pos_;
        break;
    case BottomRight:
        beg_ = ViewPort2World(start - Triple(width() + gap_, 0, 0));
        break;
    case BottomCenter:
        beg_ = ViewPort2World(start - Triple(width() / 2, -gap_, 0));
        break;
    case TopRight:
        beg_ = ViewPort2World(start - Triple(width() + gap_, height(), 0));
        break;
    case TopLeft:
        beg_ = ViewPort2World(start - Triple(-gap_, height(), 0));
        break;
    case TopCenter:
        beg_ = ViewPort2World(start - Triple(width() / 2, height() + gap_, 0));
        break;
    case CenterLeft:
        beg_ = ViewPort2World(start - Triple(-gap_, height() / 2, 0));
        break;
    case CenterRight:
        beg_ = ViewPort2World(start - Triple(width() + gap_, height() / 2, 0));
        break;
    case Center:
        beg_ = ViewPort2World(start - Triple(width() / 2, height() / 2, 0));
        break;
    default:
        break;
    }
    start = World2ViewPort(beg_);
    end_ = ViewPort2World(start + Triple(width(), height(), 0));
}

void Label::draw()
{
    if (text_.isEmpty()) {
        beg_ = pos_;
        end_ = pos_;
        flagforupdate_ = false;
        return;
    }

    if (flagforupdate_) {
        update();
        flagforupdate_ = false;
    }

    if (!devicefonts_ && buf_.isNull())
        return;

    GLboolean b = GL_FALSE;
    GLint func = GL_ALWAYS;
    GLdouble v = 0.0;
    glGetBooleanv(GL_ALPHA_TEST, &b);
    glGetIntegerv(GL_ALPHA_TEST_FUNC, &func);
    glGetDoublev(GL_ALPHA_TEST_REF, &v);

    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_NOTEQUAL, 0.0f);
    GLint blsrc = GL_ONE, bldst = GL_ZERO;
    glGetIntegerv(GL_BLEND_SRC, &blsrc);
    glGetIntegerv(GL_BLEND_DST, &bldst);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); // the text is antialiased

    convert2screen();
    worldRasterPos(beg_.x, beg_.y, beg_.z);

    if (devicefonts_) {
        QString family = font_.family().trimmed();
        if (family.isEmpty())
            family = QStringLiteral("Arial");
        int ptSize = font_.pointSize();
        if (ptSize <= 0) {
            if (font_.pointSizeF() > 0.0)
                ptSize = qRound(font_.pointSizeF());
            else if (font_.pixelSize() > 0)
                ptSize = font_.pixelSize();
            else
                ptSize = 12;
        }
        const QByteArray utf8Text = text_.toUtf8();
        const QByteArray utf8Family = family.toUtf8();
        drawDeviceText(utf8Text.constData(), utf8Family.constData(), ptSize, pos_, color, anchor_,
                       gap_);
    } else {
        int w = tex_.width();
        int h = tex_.height();
        drawDevicePixels(w, h, GL_RGBA, GL_UNSIGNED_BYTE, tex_.bits());
        //    glDrawPixels(w, h, GL_RGBA, GL_UNSIGNED_BYTE, tex_.bits());
    }

    glBlendFunc(static_cast<GLenum>(blsrc), static_cast<GLenum>(bldst));
    glAlphaFunc(static_cast<GLenum>(func), static_cast<GLclampf>(v));
    Enable(GL_ALPHA_TEST, b);
}

double Label::width() const
{
    if (pm_.width() > 0)
        return pm_.width();
    if (text_.isEmpty())
        return 0.0;
    return QFontMetrics(font_).size(Qwt3D::SingleLine, text_).width();
}

double Label::height() const
{
    if (pm_.height() > 0)
        return pm_.height();
    if (text_.isEmpty())
        return 0.0;
    return QFontMetrics(font_).size(Qwt3D::SingleLine, text_).height();
}
