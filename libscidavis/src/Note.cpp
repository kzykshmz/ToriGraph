/***************************************************************************
    File                 : Note.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief,
                           Tilman Benkert,
                                          Knut Franke
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net,
                           knut.franke*gmx.de
    Description          : Notes window class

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
#include "Note.h"
#include "ScriptEdit.h"

#include <QDateTime>
#include <QLayout>
#include <QApplication>
#include <QPrinter>
#include <QPainter>
#include <QPaintDevice>
#include <QVBoxLayout>
#include <QPrintDialog>

Note::Note(ScriptingEnv *env, const QString &label, QWidget *parent, const char *name,
           Qt::WindowFlags f)
    : MyWidget(label, parent, name, f)
{
    init(env);
}

void Note::init(ScriptingEnv *env)
{
    autoExec = false;
    QDateTime dt = QDateTime::currentDateTime();
    setBirthDate(QLocale().toString(dt));

    te = new ScriptEdit(env, this, name());
    te->setContext(this);
    this->setWidget(te);

    setGeometry(0, 0, 500, 200);
    connect(te, SIGNAL(textChanged()), this, SLOT(modifiedNote()));
}

void Note::modifiedNote()
{
    emit modifiedWindow(this);
}

namespace {

QString escapeNoteClosingTags(const QString &text)
{
    QString out = text;
    for (const QLatin1String tag : { QLatin1String("/content>"), QLatin1String("/note>") }) {
        int searchFrom = 0;
        while ((searchFrom = out.indexOf(tag, searchFrom)) != -1) {
            int bs = searchFrom;
            while (bs > 0 && out.at(bs - 1) == QLatin1Char('\\'))
                --bs;
            if (bs > 0 && out.at(bs - 1) == QLatin1Char('<')) {
                out.insert(searchFrom, QLatin1Char('\\'));
                searchFrom += 1 + tag.size();
            } else {
                searchFrom += tag.size();
            }
        }
    }
    return out;
}

QString unescapeNoteClosingTags(const QString &text)
{
    QString out = text;
    for (const QLatin1String tag : { QLatin1String("/content>"), QLatin1String("/note>") }) {
        int searchFrom = 0;
        while ((searchFrom = out.indexOf(tag, searchFrom)) != -1) {
            int bs = searchFrom;
            while (bs > 0 && out.at(bs - 1) == QLatin1Char('\\'))
                --bs;
            if (bs < searchFrom && bs > 0 && out.at(bs - 1) == QLatin1Char('<')) {
                out.remove(searchFrom - 1, 1);
                searchFrom += tag.size() - 1;
            } else {
                searchFrom += tag.size();
            }
        }
    }
    return out;
}

} // namespace

QString Note::saveToString(const QString &info)
{
    QString s = "<note>\n";
    s += QString(name()) + "\t" + birthDate() + "\n";
    s += info;
    s += "WindowLabel\t" + windowLabel() + "\t" + QString::number(captionPolicy()) + "\n";
    s += "AutoExec\t" + QString(autoExec ? "1" : "0") + "\n";
    s += "<content>\n" + escapeNoteClosingTags(te->toPlainText()) + "\n</content>";
    s += "\n</note>\n";
    return s;
}

void Note::restore(const QStringList &data)
{
    // A hand-made or damaged <note> block may carry no body lines at all: restore an empty
    // note instead of dereferencing data.begin() == data.end().
    QStringList::ConstIterator line = data.begin();
    if (line == data.end())
        return;

    const QStringList fields = (*line).split("\t");
    if (fields[0] == "AutoExec") {
        setAutoexec(fields.value(1) == "1");
        line++;
    }

    if (line != data.end() && *line == "<content>")
        line++;
    QStringList text;
    while (line != data.end() && *line != "</content>")
        text << unescapeNoteClosingTags(*line++);
    te->insertPlainText(text.join(QLatin1Char('\n')));
    te->document()->clearUndoRedoStacks(); // opening is no edit: Undo must not erase the text
}

void Note::setAutoexec(bool exec)
{
    autoExec = exec;
    QPalette palette;
    if (autoExec)
        palette.setColor(te->backgroundRole(), QColor(255, 239, 185));
    te->setPalette(palette);
}
