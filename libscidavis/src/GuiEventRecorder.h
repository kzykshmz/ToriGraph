/***************************************************************************
    File                 : GuiEventRecorder.h
    Project              : ToriGraph (SciDAVis)
    --------------------------------------------------------------------
    Description          : Record the user's mouse / keyboard operations to JSON and
                           replay them (GUI regression checks of drag, double-click,
                           wheel and key handling), with a final screenshot.
 ***************************************************************************/
#ifndef GUI_EVENT_RECORDER_H
#define GUI_EVENT_RECORDER_H

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QSize>
#include <QString>

class ApplicationWindow;
class QEvent;
class QMenu;
class QWidget;

//! Options of GuiEventRecorder::replay().
struct GuiReplayOptions
{
    //! Playback speed: 1 = recorded timing, 2 = twice as fast, 0 (or less) = no waiting.
    double speed = 1.0;
    //! Longest wait between two events in ms (after applying #speed).
    int maxGapMs = 2000;
    //! Time given to the GUI after the last event, before the screenshot (ms).
    int settleMs = 100;
    //! The whole replay is stopped with an error after this many ms.
    int timeoutMs = 120000;
    //! "auto": in graph windows relative to the layer (inside the plot area as a fraction of
    //! the canvas; near or beyond a layer edge as the distance to that edge); elsewhere the
    //! recorded pixels, or the fraction of the widget size if the widget has another size.
    //! "pixel": always the recorded pixels. "relative": fractions also for same-size widgets.
    QString coords = QStringLiteral("auto");
    //! Key presses are offered to the shortcut map first, as for real key presses.
    bool shortcuts = true;
    //! Write a PNG here when the replay ends (empty = no screenshot).
    QString screenshotPath;
    //! "main" (main window), "screen" (whole screen), "active" (active window) or the name
    //! of a project window (e.g. "Graph1").
    QString screenshotTarget = QStringLiteral("main");
};

//! Outcome of GuiEventRecorder::replay().
struct GuiReplayResult
{
    bool ok = false;
    int played = 0; //!< events delivered
    int total = 0; //!< events in the recording
    int failedIndex = -1; //!< index of the event that could not be replayed
    QString error; //!< readable reason when !ok
    QJsonObject failedTarget; //!< target description of the failed event
    QString screenshotPath; //!< written PNG (empty if none)
    QSize screenshotSize;
    bool closedModal = false; //!< a menu / dialog left open by the replay had to be closed
    qint64 elapsedMs = 0;

    QJsonObject toJson() const;
};

/*!\brief Records mouse, wheel and key events delivered to widgets and replays them.
 *
 * Recording is only active between start() and stop(), which the user (Help > Developer menu)
 * or a script (JSON-RPC gui.record_start / gui.record_stop) triggers explicitly; nothing is
 * written anywhere except where the caller saves the returned JSON. Keys typed into password
 * fields (QLineEdit with a non-normal echo mode) are never recorded.
 *
 * A recorded event names its target widget relative to a stable anchor: a project window
 * (MultiLayer, Table, ...) by name, the main window, or a visible top-level window (dialog,
 * popup) by class. Below the anchor the widget is a path of (class, objectName, index among
 * siblings of that class) steps. Positions are widget-relative pixels plus fractions of the
 * widget size and, in graph windows, the fraction of the layer's plot canvas.
 */
class GuiEventRecorder : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        //! Also record mouse moves with no button pressed (hover). Off by default.
        bool recordHover = false;
        //! Drag moves closer together than this are thinned (the last one is kept).
        int moveIntervalMs = 15;
    };

    static GuiEventRecorder *instance();

    //! Starts recording events of \a app. Returns false (with \a error) if already recording.
    bool start(ApplicationWindow *app, const Options &options, QString *error = nullptr);
    bool start(ApplicationWindow *app) { return start(app, Options()); }
    //! Stops recording and returns the recording (an empty object if none was running).
    QJsonObject stop();
    bool isRecording() const { return d_recording; }
    int eventCount() const { return d_events.size(); }
    int skippedPasswordKeys() const { return d_skipped_password_keys; }

    static bool saveToFile(const QJsonObject &recording, const QString &path,
                           QString *error = nullptr);
    static QJsonObject loadFromFile(const QString &path, QString *error = nullptr);

    //! Replays \a recording synchronously (runs a local event loop; menus and modal dialogs
    //! opened by the replay keep receiving the following events).
    static GuiReplayResult replay(ApplicationWindow *app, const QJsonObject &recording,
                                  const GuiReplayOptions &options = GuiReplayOptions());
    static bool isReplaying();

    //! Stable description of \a w (see class documentation).
    static QJsonObject describeWidget(QWidget *w, ApplicationWindow *app);
    //! Finds the widget described by \a target; nullptr with a readable \a error otherwise.
    static QWidget *resolveWidget(ApplicationWindow *app, const QJsonObject &target,
                                  QString *error = nullptr);
    //! Delivers \a ev to \a target the way a real user event arrives (spontaneous, through
    //! QApplication::notify, so focus handling and propagation to parents happen).
    static bool deliverAsUser(QWidget *target, QEvent *ev);
    //! Removes trailing events aimed at menus / the menu bar (the clicks that stopped a
    //! recording from the menu).
    static QJsonObject trimTrailingMenuEvents(const QJsonObject &recording);
    //! Grabs a PNG-ready QPixmap of "main", "active", "screen", a project window name, or a
    //! widget matching \a target by objectName.
    static QPixmap grabScreenshot(ApplicationWindow *app, const QString &target,
                                  QString *error = nullptr);

    //! Adds Help > Developer > "Start/Stop Recording Operations" and "Replay Recording...".
    static void addDeveloperMenu(QMenu *help, ApplicationWindow *app);
    //! Sets the texts of addDeveloperMenu() again in the current UI language.
    static void retranslateDeveloperMenu(QMenu *help);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit GuiEventRecorder(QObject *parent = nullptr);
    void recordEvent(QWidget *w, QEvent *e);
    QJsonObject commonFields(QWidget *w, const QPointF &localPos);
    void flushPendingMove();
    void appendEvent(QWidget *w, const QJsonObject &ev, int type, const QString &sig);

    static void toggleRecordingFromMenu(ApplicationWindow *app);
    static void replayFromMenu(ApplicationWindow *app);

    bool d_recording = false;
    QPointer<ApplicationWindow> d_app;
    Options d_options;
    QElapsedTimer d_clock;
    QJsonArray d_events;
    int d_skipped_password_keys = 0;
    QString d_started_at;

    // Propagation of one event to parent widgets is not recorded twice.
    QPointer<QWidget> d_last_receiver;
    int d_last_type = 0;
    QString d_last_sig;

    // Drag-move thinning.
    qint64 d_last_move_ms = -1000000;
    bool d_has_pending_move = false;
    QJsonObject d_pending_move;
    QPointer<QWidget> d_pending_move_receiver;
};

#endif // GUI_EVENT_RECORDER_H
