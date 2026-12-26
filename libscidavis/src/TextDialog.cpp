/***************************************************************************
    File                 : TextDialog.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Text label/axis label options dialog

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

#include "TextDialog.h"
#include "ApplicationWindow.h"
#include "CanvasInlineTextEditor.h"
#include "Graph.h"
#include "PlotStyleLimits.h"
#include "SafeModalDialog.h"

#include <QFontDialog>
#include <QColorDialog>
#include <QFont>
#include <QGroupBox>
#include <QTextEdit>
#include <QTextCursor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>

namespace {
//! Clamp a font's point size to the range shared with every other font-size spin box
//! (PlotStyleLimits::kFontSizeMin..kFontSizeMax), so a value typed or stored elsewhere is never
//! shown clamped in the spin box while the real font keeps a different size.
void clampFontPointSize(QFont &f)
{
    const double pt = PlotStyleLimits::effectiveFontPointSizeF(f, 12.0);
    const double clamped = qBound(PlotStyleLimits::kFontSizeMin, pt, PlotStyleLimits::kFontSizeMax);
    if (f.pointSizeF() <= 0.0 || qAbs(clamped - pt) > 1e-9)
        f.setPointSizeF(clamped);
}
} // namespace

namespace {
int alphaToOpacityPct(int alpha)
{
    return qBound(0, qRound(alpha * 100.0 / 255.0), 100);
}

int opacityPctToAlpha(int pct)
{
    return qBound(0, qRound(pct * 255.0 / 100.0), 255);
}
} // namespace

TextDialog::TextDialog(TextType type, QWidget *parent, Qt::WindowFlags fl) : QDialog(parent, fl)
{
    setWindowTitle(tr("Text options"));
    setSizeGripEnabled(true);

    textType = type;
    selectedFont = QFont(QStringLiteral("Arial"));
    selectedFont.setPointSizeF(12.0);
    buttonDefault = nullptr;

    // top groupbox
    groupBox1 = new QGroupBox(QString());

    // grid layout for top groupbox
    QGridLayout *topLayout = new QGridLayout(groupBox1);
    // add text color label
    topLayout->addWidget(new QLabel(tr("Text Color")), 0, 0);

    colorBtn = new ColorButton();
    // add color button
    topLayout->addWidget(colorBtn, 0, 1);

    // add font label
    topLayout->addWidget(new QLabel(tr("Font")), 1, 0);

    buttonFont = new QPushButton(tr("&Font"));
    buttonFont->setAutoDefault(false);
    boxFontSize = new PlotStyleLimits::FractionalPtSpinBox();
    boxFontSize->setRange(PlotStyleLimits::kFontSizeMin, PlotStyleLimits::kFontSizeMax);
    boxFontSize->setSingleStep(PlotStyleLimits::kFontSizeStep);
    boxFontSize->setValue(PlotStyleLimits::effectiveFontPointSizeF(selectedFont, 12.0));
    // "Font Size (pt)" is the key already present in ja_dictionary.tsv.
    boxFontSize->setToolTip(tr("Font Size (pt)"));

    QHBoxLayout *fontRowLayout = new QHBoxLayout();
    fontRowLayout->setContentsMargins(0, 0, 0, 0);
    fontRowLayout->setSpacing(4);
    fontRowLayout->addWidget(buttonFont);
    fontRowLayout->addWidget(boxFontSize);

    // add font button + fractional pt spinbox
    topLayout->addLayout(fontRowLayout, 1, 1);

    if (textType == TextDialog::AxisTitle) {
        // add label "alignment"
        topLayout->addWidget(new QLabel(tr("Alignment")), 2, 0);
        alignmentBox = new QComboBox();
        alignmentBox->addItem(tr("Center"));
        alignmentBox->addItem(tr("Left"));
        alignmentBox->addItem(tr("Right"));
        // add alignment combo box
        topLayout->addWidget(alignmentBox, 2, 1);
    } else {
        // add label "frame"
        topLayout->addWidget(new QLabel(tr("Frame")), 2, 0);
        backgroundBox = new QComboBox();
        backgroundBox->addItem(tr("None"));
        backgroundBox->addItem(tr("Rectangle"));
        backgroundBox->addItem(tr("Shadow"));
        topLayout->addWidget(backgroundBox, 2, 1);
    }

    if (textType == TextDialog::TextMarker) { // TODO: Sometime background features for axes lables
                                              // should be implemented
        topLayout->addWidget(new QLabel(tr("Opacity")), 3, 0);
        boxBackgroundTransparency = new QSpinBox();
        boxBackgroundTransparency->setRange(0, 100);
        boxBackgroundTransparency->setSingleStep(5);
        boxBackgroundTransparency->setSuffix(QStringLiteral("%"));
        boxBackgroundTransparency->setWrapping(false);
        boxBackgroundTransparency->setSpecialValueText(tr("Transparent"));
        // add background button
        topLayout->addWidget(boxBackgroundTransparency, 3, 1);

        // add label "background color"
        topLayout->addWidget(new QLabel(tr("Background color")), 4, 0);
        backgroundBtn = new ColorButton(groupBox1);
        backgroundBtn->setEnabled(false);
        // add background button
        topLayout->addWidget(backgroundBtn, 4, 1);

        topLayout->addWidget(new QLabel(tr("Rotation")), 5, 0);
        boxAngle = new QSpinBox();
        boxAngle->setRange(-360, 360);
        boxAngle->setSingleStep(15);
        boxAngle->setWrapping(true);
        boxAngle->setSuffix(QStringLiteral("\u00B0"));
        boxAngle->setValue(d_angle);
        topLayout->addWidget(boxAngle, 5, 1);
        connect(boxAngle, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [this](int ang) { d_angle = ang; });

        connect(boxBackgroundTransparency, SIGNAL(valueChanged(int)), this,
                SLOT(updateTransparency(int)));
        connect(backgroundBtn, SIGNAL(changed(const QColor &)), this,
                SLOT(pickBackgroundColor(const QColor &)));

        buttonDefault = new QPushButton(tr("Set As &Default"));
        buttonDefault->setAutoDefault(false);
        connect(buttonDefault, SIGNAL(clicked()), this, SLOT(setDefaultValues()));
    }

    topLayout->setColumnStretch(1, 1);

    textEditBox = new QTextEdit();
    textEditBox->setAcceptRichText(false);
    textEditBox->setFont(selectedFont);

    formatButtons = new TextFormatButtons(textEditBox);
    formatButtons->toggleCurveButton(textType == TextDialog::TextMarker);

    setFocusPolicy(Qt::StrongFocus);
    setFocusProxy(textEditBox);

    buttonOk = new QPushButton(tr("&OK"));
    buttonOk->setAutoDefault(true);
    buttonOk->setDefault(true);

    buttonApply = new QPushButton(tr("&Apply"));
    buttonApply->setAutoDefault(false);

    buttonCancel = new QPushButton(tr("&Cancel"));
    buttonCancel->setAutoDefault(false);

    // Keep OK / Apply / Cancel in a trailing QHBoxLayout so ToriUx keeps the footer sticky.
    QHBoxLayout *footerLayout = new QHBoxLayout();
    footerLayout->setContentsMargins(0, 4, 0, 0);
    if (buttonDefault)
        footerLayout->addWidget(buttonDefault);
    footerLayout->addStretch(1);
    footerLayout->addWidget(buttonOk);
    footerLayout->addWidget(buttonApply);
    footerLayout->addWidget(buttonCancel);

    // put everything together
    QVBoxLayout *mainLayout = new QVBoxLayout();
    mainLayout->addWidget(groupBox1);
    mainLayout->addWidget(formatButtons);
    mainLayout->addWidget(textEditBox, 1);
    mainLayout->addLayout(footerLayout);
    setLayout(mainLayout);

    // signals and slots connections
    connect(buttonOk, SIGNAL(clicked()), this, SLOT(accept()));
    connect(buttonApply, SIGNAL(clicked()), this, SLOT(apply()));
    connect(buttonCancel, SIGNAL(clicked()), this, SLOT(reject()));
    connect(buttonFont, SIGNAL(clicked()), this, SLOT(customFont()));
    connect(boxFontSize, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double pt) {
                if (pt <= 0.0)
                    return;
                selectedFont.setPointSizeF(pt);
                if (textEditBox)
                    textEditBox->setFont(selectedFont);
            });
}

void TextDialog::apply()
{
    if (selectedFont.family().trimmed().isEmpty())
        selectedFont.setFamily(QStringLiteral("Arial"));

    // A changed text converts Origin escapes (\+(), \-(), \g(), etc.) and m^2 / T_m shorthand
    // into super/subscripts and rich HTML; an untouched text keeps its exact stored form.
    QString text = textEditBox->toPlainText();
    if (text == d_initial_text)
        text = d_initial_raw_text;
    else
        text = CanvasInlineTextEditor::normalizeTypedRichText(text);

    if (textType == TextDialog::AxisTitle) {
        emit changeAlignment(alignment());
        emit changeText(text);
        emit changeColor(colorBtn->color());
        emit changeFont(selectedFont);
    } else {
        QColor c = backgroundBtn->color();
        c.setAlpha(opacityPctToAlpha(boxBackgroundTransparency->value()));
        emit values(text, angle(), backgroundBox->currentIndex(),
                    selectedFont, colorBtn->color(), c);
    }
}

void TextDialog::setDefaultValues()
{
    ApplicationWindow *app = (ApplicationWindow *)this->parent();
    if (!app)
        return;

    if (selectedFont.family().trimmed().isEmpty())
        selectedFont.setFamily(QStringLiteral("Arial"));

    QColor c = backgroundBtn->color();
    c.setAlpha(opacityPctToAlpha(boxBackgroundTransparency->value()));
    app->setLegendDefaultSettings(backgroundBox->currentIndex(), selectedFont, colorBtn->color(),
                                  c);
}

void TextDialog::accept()
{
    apply();
    QDialog::accept();
}

void TextDialog::done(int r)
{
    QDialog::done(r);
    if (testAttribute(Qt::WA_DeleteOnClose))
        deleteLater();
}

void TextDialog::setBackgroundType(int bkg)
{
    backgroundBox->setCurrentIndex(bkg);
}

int TextDialog::alignment()
{
    int align = -1;
    switch (alignmentBox->currentIndex()) {
    case 0:
        align = Qt::AlignHCenter;
        break;

    case 1:
        align = Qt::AlignLeft;
        break;

    case 2:
        align = Qt::AlignRight;
        break;
    }
    return align;
}

void TextDialog::setAlignment(int align)
{
    switch (align) {
    case Qt::AlignHCenter:
        alignmentBox->setCurrentIndex(0);
        break;
    case Qt::AlignLeft:
        alignmentBox->setCurrentIndex(1);
        break;
    case Qt::AlignRight:
        alignmentBox->setCurrentIndex(2);
        break;
    }
}

void TextDialog::customFont()
{
    QPointer<TextDialog> self(this);
    SafeWidgetGuard<QFontDialog> dlgGuard{
        QPointer<QFontDialog>(new QFontDialog(selectedFont, this))
    };
    if (!dlgGuard.ptr)
        return;
    const int res = dlgGuard.ptr->exec();
    if (!self || !dlgGuard.ptr || res != QDialog::Accepted)
        return;
    QFont fnt = dlgGuard.ptr->selectedFont();
    if (fnt.family().trimmed().isEmpty())
        fnt.setFamily(QStringLiteral("Arial"));
    selectedFont = PlotStyleLimits::preserveFractionalPtAfterFontDialog(selectedFont, fnt);
    clampFontPointSize(selectedFont);
    if (boxFontSize) {
        QSignalBlocker sb(boxFontSize);
        boxFontSize->setValue(PlotStyleLimits::effectiveFontPointSizeF(selectedFont, 12.0));
    }
    if (textEditBox)
        textEditBox->setFont(selectedFont);
}

void TextDialog::setAngle(int angle)
{
    d_angle = angle;
    if (boxAngle) {
        QSignalBlocker blk(boxAngle);
        boxAngle->setValue(angle);
    }
}

int TextDialog::angle()
{
    return boxAngle ? boxAngle->value() : d_angle;
}

void TextDialog::setText(const QString &t)
{
    d_initial_raw_text = t;
    const QString editable = CanvasInlineTextEditor::htmlToOriginRichText(t);
    d_initial_text = editable;
    QTextCursor cursor = textEditBox->textCursor();
    // select the whole (old) text
    cursor.movePosition(QTextCursor::Start);
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    // replace old text
    cursor.insertText(editable);
    // select the whole (new) text
    cursor.movePosition(QTextCursor::Start);
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    // this line makes the selection visible to the user
    // (the 2 lines above only change the selection in the
    // underlying QTextDocument)
    textEditBox->setTextCursor(cursor);
    // give focus back to text edit
    textEditBox->setFocus();
}

void TextDialog::setTextColor(QColor c)
{
    colorBtn->setColor(c);
}

void TextDialog::setBackgroundColor(QColor c)
{
    const int pct = alphaToOpacityPct(c.alpha());
    boxBackgroundTransparency->setValue(pct);
    backgroundBtn->setEnabled(pct > 0);
    backgroundBtn->setColor(c);
}

void TextDialog::setFont(const QFont &fnt)
{
    selectedFont = fnt;
    if (selectedFont.family().trimmed().isEmpty())
        selectedFont.setFamily(QStringLiteral("Arial"));
    const double pt = PlotStyleLimits::effectiveFontPointSizeF(selectedFont, -1.0);
    if (pt <= 0.0 && selectedFont.pixelSize() <= 0)
        selectedFont.setPointSizeF(12.0);
    else if (pt > 0.0)
        selectedFont.setPointSizeF(pt);
    if (selectedFont.pointSizeF() > 0.0)
        clampFontPointSize(selectedFont);
    if (boxFontSize) {
        QSignalBlocker sb(boxFontSize);
        boxFontSize->setValue(PlotStyleLimits::effectiveFontPointSizeF(selectedFont, 12.0));
    }
    if (textEditBox)
        textEditBox->setFont(selectedFont);
}

void TextDialog::updateTransparency(int pct)
{
    const int alpha = opacityPctToAlpha(pct);
    if (alpha != backgroundBtn->color().alpha()) {
        QColor c = backgroundBtn->color();
        c.setAlpha(alpha);
        backgroundBtn->setColor(c);
    }
    backgroundBtn->setEnabled(pct > 0);
}

void TextDialog::pickBackgroundColor(const QColor &c)
{
    const int pct = alphaToOpacityPct(c.alpha());
    if (pct != boxBackgroundTransparency->value()) {
        boxBackgroundTransparency->setValue(pct);
    }
}
