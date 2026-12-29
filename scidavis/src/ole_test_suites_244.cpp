/***************************************************************************
    File                 : ole_test_suites_244.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 244: folders, windows, renaming and notes in the Project Explorer.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Folder.h"
#include "Note.h"
#include "Table.h"

#include <QCheckBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMenu>
#include <QTemporaryDir>

namespace {
int g244Failures = 0;

void check244(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g244Failures;
    std::cerr << "Suite 244 FAIL: " << what.toStdString() << std::endl;
}

void pump244(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win244
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win244(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump244();
    }
    ~Win244()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};

//! The folder called \a name below \a from
Folder *folder244(Folder *from, const QString &name)
{
    if (from->name() == name)
        return from;
    for (Folder *sub : from->folders())
        if (Folder *f = folder244(sub, name))
            return f;
    return nullptr;
}

//! The row of the window list (the right-hand or lower pane) called \a name
QTreeWidgetItem *row244(ApplicationWindow *w, const QString &name)
{
    for (int i = 0; i < w->lv.topLevelItemCount(); ++i)
        if (w->lv.topLevelItem(i)->text(0) == name)
            return w->lv.topLevelItem(i);
    return nullptr;
}

QStringList names244(Folder *f)
{
    QStringList s;
    for (MyWidget *m : f->windowsList())
        s << m->name();
    s.sort();
    return s;
}

//! A new project: root with table T0 and note N0, A with TA1, A/Sub with TS, B with TB. The root is open.
struct Tree244
{
    ApplicationWindow *w;
    Folder *root;
    explicit Tree244(ApplicationWindow *app) : w(app), root(app->projectFolder())
    {
        w->folders.setCurrentItem(root->folderListItem());
        for (Folder *f : root->folders())
            w->deleteFolder(f);
        for (MyWidget *m : root->windowsList()) {
            m->askOnCloseEvent(false);
            w->closeWindow(m);
        }
        add(root, "A");
        add(folder("A"), "Sub");
        add(root, "B");
        table("TA1", folder("A"));
        table("TS", folder("Sub"));
        table("TB", folder("B"));
        table("T0", root);
        w->newNote("N0")->askOnCloseEvent(false);
        pump244();
        w->savedProject();
    }
    Folder *folder(const QString &name) const { return folder244(root, name); }
    void open(Folder *f) const { w->folders.setCurrentItem(f->folderListItem()); }
    void add(Folder *in, const QString &name) const
    {
        open(in);
        w->addFolder();
        w->renameFolder(in->folders().last()->folderListItem(), 0, name);
    }
    void table(const QString &name, Folder *in) const
    {
        open(in);
        w->newTable(name, 3, 2)->askOnCloseEvent(false);
    }
    void drag(const QStringList &rows, QTreeWidgetItem *dest) const
    {
        QList<QTreeWidgetItem *> items;
        for (const QString &r : rows)
            items << row244(w, r);
        w->dragFolderItems(items);
        w->dropFolderItems(dest);
        pump244();
    }
};

// 244a: a folder dropped onto a folder of the list pane moves like one dropped onto the tree.
void dropOnListRow244(ApplicationWindow *w)
{
    Tree244 t(w);
    t.drag({ "A" }, row244(w, "B"));
    Folder *a = t.folder("A"), *b = t.folder("B"), *sub = t.folder("Sub");
    check244(a->parent() == b && sub->parent() == a, "a: A did not move into B");
    const bool inTree = a->folderListItem()->treeWidget() == &w->folders
            && a->folderListItem()->parent() == b->folderListItem()
            && sub->folderListItem()->parent() == a->folderListItem();
    check244(inTree, "a: the folder tree does not show A and Sub below B");
    if (!inTree)
        return; // the items are gone with the next folder change
    w->folderItemDoubleClicked(row244(w, "A"), 0);
    check244(w->currentFolder() == a && row244(w, "TA1") && row244(w, "Sub"), "a: A cannot be opened");

    // a folder and the target itself selected together: the rest of the selection counts
    Tree244 t2(w);
    t2.drag({ "A", "B" }, row244(w, "B"));
    check244(t2.folder("A")->parent() == t2.folder("B") && !w->saved,
             "a: A and B onto B: the move of A is not an edit of the project");
}

// 244b: a window listed from a subfolder leaves that folder when it is dragged to another one.
void dragFromSubfolder244(ApplicationWindow *w)
{
    auto *box = w->findChild<QCheckBox *>("explorerSubfolderCheck");
    if (!box) {
        check244(false, "b: no 'Subfolders' box");
        return;
    }
    Tree244 t(w);
    box->setChecked(true);
    t.drag({ "TA1" }, t.folder("B")->folderListItem());
    check244(names244(t.folder("A")).isEmpty()
                     && names244(t.folder("B")) == QStringList({ "TA1", "TB" }),
             "b: A: " + names244(t.folder("A")).join(",") + " B: " + names244(t.folder("B")).join(","));
    // into the open folder
    t.open(t.root);
    t.drag({ "TA1", "T0" }, t.root->folderListItem());
    check244(names244(t.root) == QStringList({ "N0", "T0", "TA1" })
                     && names244(t.folder("B")) == QStringList({ "TB" }),
             "b: into the open folder: " + names244(t.root).join(","));
    box->setChecked(false);
}

// 244c: the menu and the rename editor of a folder in the list pane do not change the open folder.
void listFolderMenu244(ApplicationWindow *w)
{
    Tree244 t(w);
    auto menu = [&](const QString &row) { return QPointer<QMenu>(w->showWindowPopupMenuImpl(row244(w, row))); };
    auto trigger = [&](const QString &row, const char *text) {
        QPointer<QMenu> m = menu(row);
        for (QAction *a : m ? m->actions() : QList<QAction *>())
            if (a->text() == ApplicationWindow::tr(text)) {
                a->trigger();
                delete m;
                pump244();
                return;
            }
        check244(false, QString("c: no action ") + text);
        delete m;
    };
    auto editor = [&]() -> QLineEdit * {
        for (QLineEdit *e : w->folders.viewport()->findChildren<QLineEdit *>())
            if (!e->isHidden())
                return e;
        return nullptr;
    };
    auto key = [&](int k) {
        if (QLineEdit *e = editor()) {
            QKeyEvent ev(QEvent::KeyPress, k, Qt::NoModifier);
            QApplication::sendEvent(e, &ev);
        } else
            check244(false, "c: no name editor");
        pump244();
    };
    auto rootIsOpen = [&](const char *when) {
        check244(w->currentFolder() == t.root
                         && w->folders.currentItem() == t.root->folderListItem() && row244(w, "T0"),
                 QString("c: open after %1: %2, tree at %3")
                         .arg(when, w->currentFolder()->name(), w->folders.currentItem()->text(0)));
    };

    delete menu("A"); // closed without a choice
    rootIsOpen("the menu");
    t.open(t.root);
    w->startRenameFolder(row244(w, "A"), 0);
    key(Qt::Key_Escape);
    rootIsOpen("Esc in the name");
    t.open(t.root);

    w->savedProject();
    w->startRenameFolder(row244(w, "A"), 0);
    if (QLineEdit *e = editor())
        e->setText("A2");
    key(Qt::Key_Return);
    rootIsOpen("a rename");
    check244(t.folder("A2") && !t.folder("A") && row244(w, "A2") && !row244(w, "A")
                     && t.folder("A2")->folderListItem()->text(0) == "A2",
             "c: F2 in the list does not rename the folder");
    trigger("A2", "&Rename");
    if (QLineEdit *e = editor())
        e->setText("B"); // taken
    key(Qt::Key_Return);
    if (editor()) // it asks again
        key(Qt::Key_Escape);
    check244(t.folder("A2") && row244(w, "A2") && t.root->folders().size() == 2,
             "c: the name of another folder was accepted");
    rootIsOpen("a refused name");

    trigger("A2", "&Delete Folder");
    check244(!t.folder("A2") && !row244(w, "A2") && t.folder("B"), "c: Delete Folder");
    rootIsOpen("Delete Folder");
    trigger("B", "New F&older");
    check244(t.root->folders().size() == 1 && t.folder("B")->folders().size() == 1,
             "c: New Folder does not go into the clicked folder");
}

// 244d: names and folders are part of the project file: changing them is an unsaved change.
void editsAreUnsaved244(ApplicationWindow *w)
{
    Tree244 t(w);
    auto expectChange = [&](const char *what) {
        check244(!w->saved, QString("d: %1 is no change").arg(what));
        w->markProjectSaved();
    };
    w->markProjectSaved();
    check244(w->saved, "d: setup");
    w->renameWindow(row244(w, "T0"), 0, "T9");
    expectChange("renaming a table");
    w->activateSubWindow(w->table("T9"));
    w->markProjectSaved();
    w->undo();
    check244(w->table("T0"), "d: Undo of the rename");
    expectChange("Undo of a rename");
    w->redo();
    check244(w->table("T9"), "d: Redo of the rename");
    expectChange("Redo of a rename");
    w->renameWindow(row244(w, "N0"), 0, "N9");
    expectChange("renaming a note");
    Matrix *m = w->newMatrix("M0", 3, 3);
    m->askOnCloseEvent(false);
    w->markProjectSaved();
    w->renameWindow(row244(w, "M0"), 0, "M9");
    expectChange("renaming a matrix");
    w->markProjectSaved();
    w->undo();
    expectChange("Undo of a matrix rename");
    w->renameWindow(m, "Bad Name!");
    check244(w->saved, "d: a refused name counts as a change");
    w->addFolder();
    expectChange("a new folder");
    Folder *f = t.root->folders().last();
    w->renameFolder(f->folderListItem(), 0, "Other");
    check244(f->name() == "Other", "d: setup, folder");
    expectChange("renaming a folder");
    w->deleteFolder(f);
    expectChange("deleting an empty folder");
}

// 244e: Duplicate, and Undo of a deletion, keep the text of a note character for character.
void noteText244(ApplicationWindow *w)
{
    Tree244 t(w);
    for (const QString &text :
         { QString("lattice <a> = 0.405 nm\nline 2\n  indented"), QString("<b> = 3\n<i> x"), QString("1 &lt; 2\nz") }) {
        Note *n = w->newNote("Text244");
        n->askOnCloseEvent(false);
        n->insert(text);
        Note *copy = qobject_cast<Note *>(w->clone(n));
        check244(copy && copy->text() == text, "e: Duplicate: " + (copy ? copy->text() : QString("none")));
        if (copy) {
            copy->askOnCloseEvent(false);
            w->closeWindow(copy);
        }
        w->deleteWindowByUser(n);
        pump244();
        w->undo();
        pump244();
        Note *back = nullptr;
        for (MyWidget *m : w->windowsList())
            if (m->name() == "Text244")
                back = qobject_cast<Note *>(m);
        check244(back && back->text() == text, "e: Undo: " + (back ? back->text() : QString("none")));
        if (back) {
            back->askOnCloseEvent(false);
            w->closeWindow(back);
        }
        pump244();
    }
}

// 244f: after a drag the explorer opens the target folder: the windows of the old one are hidden.
void dragHidesOldFolder244(ApplicationWindow *w)
{
    for (const QString &moved : { QString("N0"), QString("A") }) {
        Tree244 t(w);
        check244(w->table("T0")->isVisible(), "f: setup");
        t.drag({ moved }, t.folder("B")->folderListItem());
        check244(w->currentFolder() == t.folder("B") && w->table("TB")->isVisible(), "f: B is not open");
        check244(!w->table("T0")->isVisible(), "f: a window of the root stays on screen, moved " + moved);
        t.open(t.root);
        check244(w->table("T0")->isVisible() && !w->table("TB")->isVisible(), "f: back in the root");
    }
}

// 244g: Find with subfolders stays below the folder it starts from.
void findStaysBelow244(ApplicationWindow *w)
{
    Tree244 t(w);
    t.open(t.folder("A"));
    w->find("TB", true, false, false, true, false, true);
    check244(w->currentFolder() == t.folder("A"), "g: Find from A opened " + w->currentFolder()->name());
    w->find("B", false, false, true, true, false, true);
    check244(w->currentFolder() == t.folder("A"), "g: Find folder from A opened " + w->currentFolder()->name());
    w->find("TS", true, false, false, true, false, true);
    check244(w->currentFolder() == t.folder("Sub"), "g: Find does not find a window in a subfolder");
}

// 244h: a folder name pasted from a spreadsheet cell ends with a line break, which cut the
// <folder> line of the project file: the saved project could not be opened again.
void pastedFolderName244(ApplicationWindow *w)
{
    Tree244 t(w);
    Folder *f = t.folder("Sub");
    w->renameFolder(f->folderListItem(), 0, "Excel cell\r\n");
    check244(f->name() == "Excel cell" && f->folderListItem()->text(0) == "Excel cell", "h: " + f->name());
    w->renameFolder(f->folderListItem(), 0, "two\tcells");
    check244(f->name() == "two cells", "h: " + f->name());
    QTemporaryDir dir;
    const QString path = dir.filePath("folders.sciprj");
    check244(w->saveFolder(t.root, path), "h: save");
    QFile file(path);
    check244(file.open(QIODevice::ReadOnly) && file.readAll().contains("\n<folder>\ttwo cells\t"),
             "h: the line of the folder is cut");
}
} // namespace

int runSuite244ReviewWorkspace(ApplicationWindow *mw)
{
    g244Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win244 win(lang);
        dropOnListRow244(win.w);
        dragFromSubfolder244(win.w);
        listFolderMenu244(win.w);
        editsAreUnsaved244(win.w);
        noteText244(win.w);
        dragHidesOldFolder244(win.w);
        findStaysBelow244(win.w);
        pastedFolderName244(win.w);
    }
    if (g244Failures == 0)
        std::cout << "[PASS] Suite 244 passed.\n";
    return g244Failures == 0 ? 0 : 1;
}
