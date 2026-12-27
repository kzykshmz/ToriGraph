/***************************************************************************
    File                 : Project.h
    Project              : SciDAVis
    Description          : Represents a SciDAVis project.
    --------------------------------------------------------------------
    Copyright            : (C) 2007 Tilman Benkert (thzs*gmx.net)
    Copyright            : (C) 2007 Knut Franke (knut.franke*gmx.de)
                           (replace * with @ in the email addresses)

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
#ifndef PROJECT_H
#define PROJECT_H

#include "core/future_Folder.h"
#include "core/interfaces.h"

#include <QPointer>

class QString;
class ProjectWindow;
class QAction;
class AbstractScriptingEngine;

//! Represents a SciDAVis project.
/**
 * Project manages an undo stack and is responsible for creating ProjectWindow instances
 * as views on itself.
 */
class Project : public ::future::Folder
{
    Q_OBJECT

public:
    //! MDI subwindow visibility setting
    enum MdiWindowVisibility { folderOnly, folderAndSubfolders, allMdiWindows };

public:
    Project();
    ~Project();

    //!\name Reimplemented from AbstractAspect
    //@{
    virtual const Project *project() const { return this; }
    virtual Project *project() { return this; }
    virtual QUndoStack *undoStack() const;
    void beginSuppressUndo();
    void endSuppressUndo();
    bool isUndoSuppressed() const;
    //! Everything recorded until endUndoStep() is one Undo step (see ScopedProjectUndoStep).
    void beginUndoStep();
    void endUndoStep();
    //! Called before a command is recorded: opens the step of beginUndoStep(), if there is one.
    void openUndoStep(const QString &text);
    //! True from the first command of the step on: a macro within it adds no level of its own.
    bool isUndoStepOpen() const;
    void retainSuppressedRemovedAspect(AbstractAspect *aspect);
    void purgeSuppressedRemovedAspects();
    virtual QString path() const { return ""; }
#ifndef LEGACY_CODE_0_2_x
    virtual ProjectWindow *view();
#else
    virtual void *view();
#endif
    virtual QMenu *createContextMenu() const;
    //@}
    virtual QMenu *createFolderContextMenu(const ::future::Folder *folder) const;

    AbstractScriptingEngine *scriptingEngine() const;

    void setMdiWindowVisibility(MdiWindowVisibility visibility);
    MdiWindowVisibility mdiWindowVisibility() const;
    void setFileName(const QString &file_name);
    QString fileName() const;

    static ConfigPageWidget *makeConfigPage();
    static QString configPageLabel();

    //! \name serialize/deserialize
    //@{
    //! Save as XML
    virtual void save(QXmlStreamWriter *) const;
    //! Load from XML
    virtual bool load(XmlStreamReader *);
    //@}

private:
    class Private;
    Private *d;

    friend class ProjectConfigPage;
};

//! RAII helper that suppresses Project undo-stack pushes while in scope.
class ScopedProjectUndoSuppressor
{
public:
    explicit ScopedProjectUndoSuppressor(Project *project = nullptr) : d_project(project)
    {
        if (d_project)
            d_project->beginSuppressUndo();
    }
    ~ScopedProjectUndoSuppressor()
    {
        if (d_project)
            d_project->endSuppressUndo();
    }
    ScopedProjectUndoSuppressor(const ScopedProjectUndoSuppressor &) = delete;
    ScopedProjectUndoSuppressor &operator=(const ScopedProjectUndoSuppressor &) = delete;
    ScopedProjectUndoSuppressor(ScopedProjectUndoSuppressor &&other) noexcept
        : d_project(other.d_project)
    {
        other.d_project.clear();
    }
    ScopedProjectUndoSuppressor &operator=(ScopedProjectUndoSuppressor &&other) noexcept
    {
        if (this != &other) {
            if (d_project)
                d_project->endSuppressUndo();
            d_project = other.d_project;
            other.d_project.clear();
        }
        return *this;
    }

private:
    QPointer<Project> d_project;
};

//! RAII helper: one user action that records several commands (a result sheet that is created and
//! filled) becomes one Undo step. The step is opened by the first command, so that an action that
//! records nothing leaves no empty step and keeps the Redo entries.
class ScopedProjectUndoStep
{
public:
    explicit ScopedProjectUndoStep(Project *project) : d_project(project)
    {
        if (d_project)
            d_project->beginUndoStep();
    }
    ~ScopedProjectUndoStep()
    {
        if (d_project)
            d_project->endUndoStep();
    }
    ScopedProjectUndoStep(const ScopedProjectUndoStep &) = delete;
    ScopedProjectUndoStep &operator=(const ScopedProjectUndoStep &) = delete;

private:
    QPointer<Project> d_project;
};

#endif // ifndef PROJECT_H
