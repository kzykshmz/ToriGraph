/***************************************************************************
    File                 : UsageLog.h
    Description          : Optional usage record kept only on this PC (GUI improvement
                           item 12). Off by default. When on, it appends one JSON line per
                           event to <AppLocalData>/usage_log.jsonl:
                             {"t":"2026-12-07T10:00:00","k":"action","n":"actionNewGraph"}
                           Kinds: action (QAction objectName), undo, redo, dialog (class name of
                           the dialog), entry (fixed id of a main entry point such as the
                           inspector). No data (values, file names, typed text) is recorded and
                           nothing is ever sent over the network. The file is capped; the
                           oldest lines are dropped first.
 ***************************************************************************/
#ifndef TORIGRAPH_USAGE_LOG_H
#define TORIGRAPH_USAGE_LOG_H

#include <QDialog>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QString>
#include <QStringList>

class ApplicationWindow;
class QLabel;
class QTimer;
class QTreeWidget;

class UsageLog : public QObject
{
    Q_OBJECT

public:
    struct Record
    {
        QString time;
        QString kind;
        QString name;
    };

    struct Summary
    {
        int records = 0;
        int undoCount = 0;
        int redoCount = 0;
        QList<QPair<QString, int>> topActions; //!< objectName, count (descending)
        QList<QPair<QString, int>> undoAfter; //!< objectName of the operation before Undo, count
        QList<QPair<QString, int>> dialogs; //!< dialog class name, count
        QList<QPair<QString, int>> entries; //!< entry point id, count
        QStringList unusedActions; //!< objectNames never recorded
    };

    static UsageLog *instance();

    bool isEnabled() const { return d_enabled; }
    //! Switch recording on/off; \a persist stores the choice in the settings
    void setEnabled(bool on, bool persist = true);
    //! Read the stored choice (default: off)
    void loadSetting();

    QString filePath() const;
    //! Tests: write somewhere else (empty = default location)
    static void setFilePathOverride(const QString &path);
    void setMaxBytes(qint64 bytes) { d_max_bytes = bytes; }
    qint64 maxBytes() const { return d_max_bytes; }

    //! Add an event (ignored when off, in automation calls, or when \a name is not a plain
    //! identifier). \a kind: action, undo, redo, dialog, entry.
    void record(const QString &kind, const QString &name);
    //! Write the buffered lines now (also done by a timer and at exit)
    void flush();
    //! Delete the file and the buffer
    void clear();
    QList<Record> readAll();

    //! Connect the main window's commands (safe to call again; new actions are added)
    void attach(ApplicationWindow *app);

    Summary summarize(const QStringList &knownActions, int topN = 20);

    //! Fixed ids of the main entry points
    static QStringList entryIds();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onActionTriggered();

private:
    explicit UsageLog(QObject *parent = nullptr);
    void updateFilter();
    void trimIfNeeded();
    void noteEntry(const QString &id);

    bool d_enabled = false;
    bool d_filter_installed = false;
    qint64 d_max_bytes = 1024 * 1024;
    QStringList d_buffer;
    QTimer *d_flush_timer = nullptr;
    QString d_last_entry;
    qint64 d_last_entry_ms = 0;
};

//! Summary screen: frequent commands, commands followed by Undo, unused commands; clear button
class UsageSummaryDialog : public QDialog
{
    Q_OBJECT

public:
    explicit UsageSummaryDialog(ApplicationWindow *app, QWidget *parent = nullptr);
    void refresh();
    //! Tests: clear without the confirmation question
    void clearRecords(bool ask = true);

    QTreeWidget *topTree() const { return d_top; }
    QTreeWidget *undoTree() const { return d_undo; }
    QTreeWidget *unusedTree() const { return d_unused; }
    QTreeWidget *otherTree() const { return d_other; }

protected:
    void changeEvent(QEvent *e) override;

private:
    void retranslateUi();
    QString titleOf(const QString &objectName) const;

    QPointer<ApplicationWindow> d_app;
    QLabel *d_status = nullptr;
    class QTabWidget *d_tabs = nullptr;
    QTreeWidget *d_top = nullptr, *d_undo = nullptr, *d_unused = nullptr, *d_other = nullptr;
    class QPushButton *d_btn_clear = nullptr, *d_btn_close = nullptr;
    class QCheckBox *d_enable = nullptr;
};

#endif // TORIGRAPH_USAGE_LOG_H
