/***************************************************************************
    File                 : FirstRunGuide.cpp
    Description          : First-run guide for graphs (GUI improvement item 11)
 ***************************************************************************/
#include "FirstRunGuide.h"

#include "ApplicationWindow.h"
#include "I18nJapanese.h"
#include "MultiLayer.h"
#include "UserAssist.h"

#include <mutex>

#include <QApplication>
#include <QCheckBox>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMdiArea>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

namespace {

const char kDismissedKey[] = "/UX/FirstRunGuide/Dismissed";
bool s_shownThisSession = false;
bool s_pending = false;

} // namespace

namespace ToriFirstRunGuide {

bool isDismissed()
{
    return ApplicationWindow::getSettings().value(QLatin1String(kDismissedKey), false).toBool();
}

void setDismissed(bool dismissed)
{
    QSettings &st = ApplicationWindow::getSettings();
    if (dismissed)
        st.setValue(QLatin1String(kDismissedKey), true);
    else
        st.remove(QLatin1String(kDismissedKey));
    st.sync();
}

QString autoShowBlocker(ApplicationWindow *app, MultiLayer *ml)
{
    if (!app || !ml)
        return QStringLiteral("no graph");
    if (qApp && qApp->property("torigraph_automated_test").toBool())
        return QStringLiteral("automated test");
    if (qApp && qApp->property("torigraph_noninteractive").toBool())
        return QStringLiteral("script or SDK call");
    if (qApp && qApp->property("torigraph_headless_process").toBool())
        return QStringLiteral("headless process");
    if (app->isNonInteractive())
        return QStringLiteral("headless or batch window");
    if (app->isOleEmbeddedMode())
        return QStringLiteral("OLE embedding");
    if (s_shownThisSession)
        return QStringLiteral("already shown");
    if (isDismissed())
        return QStringLiteral("dismissed");
    return QString();
}

void graphActivated(ApplicationWindow *app, MultiLayer *ml)
{
    // Decided now: an RPC call that creates and activates a graph has the non-interactive flag
    // set only while it runs.
    if (s_pending || !autoShowBlocker(app, ml).isEmpty())
        return;
    s_pending = true;
    QPointer<ApplicationWindow> appGuard(app);
    QPointer<MultiLayer> mlGuard(ml);
    QTimer::singleShot(400, ml, [appGuard, mlGuard]() {
        s_pending = false;
        if (!appGuard || !mlGuard)
            return;
        if (!autoShowBlocker(appGuard, mlGuard).isEmpty())
            return;
        if (appGuard->d_workspace.activeSubWindow() != mlGuard.data())
            return;
        showOn(mlGuard);
    });
}

QWidget *cardOn(MultiLayer *ml)
{
    if (!ml)
        return nullptr;
    for (FirstRunGuideCard *c :
         ml->findChildren<FirstRunGuideCard *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (c && c->isVisible())
            return c;
    }
    return nullptr;
}

QWidget *showOn(MultiLayer *ml)
{
    if (!ml)
        return nullptr;
    s_shownThisSession = true;
    if (QWidget *existing = cardOn(ml)) {
        existing->raise();
        return existing;
    }
    auto *card = new FirstRunGuideCard(ml);
    card->show();
    card->raise();
    return card;
}

bool shownThisSession()
{
    return s_shownThisSession;
}

void resetSessionState()
{
    s_shownThisSession = false;
    s_pending = false;
}

} // namespace ToriFirstRunGuide

// ============================================================================

FirstRunGuideCard::FirstRunGuideCard(MultiLayer *graph) : QFrame(graph), d_graph(graph)
{
    setObjectName(QStringLiteral("FirstRunGuideCard"));
    setAttribute(Qt::WA_DeleteOnClose, true);
    setStyleSheet(QStringLiteral(
            "QFrame#FirstRunGuideCard { background: #EFF6FF; border: 1px solid #93C5FD;"
            " border-radius: 8px; }"
            "QFrame#FirstRunGuideCard QLabel { background: transparent; border: none; }"
            "QFrame#FirstRunGuideCard QPushButton { padding: 2px 10px; }"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(6);
    d_title = new QLabel(this);
    QFont f = d_title->font();
    f.setBold(true);
    d_title->setFont(f);
    layout->addWidget(d_title);
    d_body = new QLabel(this);
    d_body->setObjectName(QStringLiteral("firstRunGuideBody"));
    d_body->setTextFormat(Qt::RichText);
    d_body->setWordWrap(true);
    // In a low graph window the text scrolls, so that the buttons below it stay in reach.
    d_body_area = new QScrollArea(this);
    d_body_area->setFrameShape(QFrame::NoFrame);
    d_body_area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    d_body_area->setWidgetResizable(true);
    d_body_area->setWidget(d_body);
    d_body_area->viewport()->setAutoFillBackground(false);
    d_body->setAutoFillBackground(false);
    layout->addWidget(d_body_area);
    auto *footer = new QGridLayout();
    footer->setObjectName(QStringLiteral("firstRunGuideFooterLayout"));
    footer->setContentsMargins(0, 0, 0, 0);
    footer->setHorizontalSpacing(6);
    footer->setVerticalSpacing(4);
    d_dont_show = new QCheckBox(this);
    d_dont_show->setObjectName(QStringLiteral("firstRunGuideDontShow"));
    d_dont_show->setChecked(false);
    d_btn_shortcuts = new QPushButton(this);
    d_btn_shortcuts->setObjectName(QStringLiteral("firstRunGuideShortcuts"));
    d_btn_close = new QPushButton(this);
    d_btn_close->setObjectName(QStringLiteral("firstRunGuideClose"));
    footer->addWidget(d_dont_show, 0, 0);
    footer->setColumnStretch(1, 1);
    footer->addWidget(d_btn_shortcuts, 0, 2);
    footer->addWidget(d_btn_close, 0, 3);
    layout->addLayout(footer);

    connect(d_btn_close, &QPushButton::clicked, this, &FirstRunGuideCard::closeCard);
    connect(d_btn_shortcuts, &QPushButton::clicked, this, [this]() {
        ApplicationWindow *app =
                d_graph ? qobject_cast<ApplicationWindow *>(d_graph->window()) : nullptr;
        if (!app) {
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if ((app = qobject_cast<ApplicationWindow *>(w)))
                    break;
            }
        }
        ToriUserAssist::showShortcutDialog(app);
    });

    retranslateUi();
    if (d_graph)
        d_graph->installEventFilter(this);
    // The card sits on the graph. The first click anywhere on the graph (or Esc there) puts it
    // away, so it never stays over the plot while the user works; the click itself still
    // reaches the graph.
    if (qApp)
        qApp->installEventFilter(this);
    reposition();
}

void FirstRunGuideCard::retranslateUi()
{
    static std::once_flag s_jaOnce;
    std::call_once(s_jaOnce, []() {
        auto reg = [](const char *src, const char *ja) {
            ToriGraphFullJapaneseTranslator::registerContextTranslation(
                    QStringLiteral("FirstRunGuideCard"), QString::fromUtf8(src),
                    QString::fromUtf8(ja));
        };
        reg("<b>Click</b> any frame, tick number, label, legend or curve to edit it directly "
            "(double-click or F2 for text editor).",
            "枠線・目盛数字・ラベル・凡例・曲線を<b>クリック</b>すると、"
            "その場で直接編集できます（ダブルクリック / F2 で文字入力）。");
        reg("<b>Right-click</b> any graph element for full context actions and Details.",
            "グラフ要素を<b>右クリック</b>するとメニューと詳細設定を開けます。");
    });
    d_title->setText(tr("Tips for this graph"));
    const QStringList lines = {
        tr("<b>Click</b> any frame, tick number, label, legend or curve to edit it directly "
           "(double-click or F2 for text editor)."),
        tr("<b>Drag</b> to move; drag the frame handles to resize (Ctrl+drag scales all text)."),
        d_graph && d_graph->isOriginProStyle()
                ? tr("<b>Ctrl+Wheel</b> inside the frame zooms the axes (Ctrl+R shows all data); "
                     "outside the frame it zooms the page (Ctrl+0: 100%).")
                : tr("<b>Ctrl+Wheel</b> zooms the page; Ctrl+0 returns to 100%."),
        tr("<b>Right-click</b> any graph element for full context actions and Details."),
        tr("<b>[</b> and <b>]</b> select the previous / next curve."),
    };
    QString html = QStringLiteral("<ul style=\"margin-left:-20px;\">");
    for (const QString &l : lines)
        html += QStringLiteral("<li>") + l + QStringLiteral("</li>");
    html += QStringLiteral("</ul>");
    d_body->setText(html);
    d_dont_show->setText(tr("Don't show again"));
    d_dont_show->setAccessibleName(d_dont_show->text());
    d_btn_shortcuts->setText(tr("All Shortcuts..."));
    d_btn_shortcuts->setAccessibleName(d_btn_shortcuts->text());
    d_btn_close->setText(tr("Close"));
    d_btn_close->setAccessibleName(d_btn_close->text());
    adjustSize();
    reposition();
}

void FirstRunGuideCard::changeEvent(QEvent *e)
{
    if (e && e->type() == QEvent::LanguageChange)
        retranslateUi();
    QFrame::changeEvent(e);
}

void FirstRunGuideCard::closeCard()
{
    if (d_dont_show && d_dont_show->isChecked())
        ToriFirstRunGuide::setDismissed(true);
    hide();
    close();
}

void FirstRunGuideCard::reposition()
{
    QWidget *host = parentWidget();
    if (!host)
        return;
    ensurePolished();
    const int marginsW = 24;
    const int chkW = d_dont_show ? d_dont_show->sizeHint().width() : 0;
    const int shortW = d_btn_shortcuts ? d_btn_shortcuts->sizeHint().width() : 0;
    const int closeW = d_btn_close ? d_btn_close->sizeHint().width() : 0;
    const int singleRowW = marginsW + chkW + shortW + closeW + 24;
    const int maxAvail = qMax(260, host->width() - 40);
    const int desiredW = qMax(440, singleRowW);
    const int w = qMin(desiredW, maxAvail);
    const bool twoRows = (w < singleRowW);

    if (auto *footer = findChild<QGridLayout *>(QStringLiteral("firstRunGuideFooterLayout"))) {
        const bool wasTwoRows = property("_tg_footer_two_rows").toBool();
        if (twoRows != wasTwoRows) {
            setProperty("_tg_footer_two_rows", twoRows);
            footer->removeWidget(d_dont_show);
            footer->removeWidget(d_btn_shortcuts);
            footer->removeWidget(d_btn_close);
            if (twoRows) {
                footer->addWidget(d_dont_show, 0, 0, 1, 4, Qt::AlignLeft | Qt::AlignVCenter);
                footer->addWidget(d_btn_shortcuts, 1, 2);
                footer->addWidget(d_btn_close, 1, 3);
            } else {
                footer->addWidget(d_dont_show, 0, 0);
                footer->addWidget(d_btn_shortcuts, 0, 2);
                footer->addWidget(d_btn_close, 0, 3);
            }
        }
    }

    setFixedWidth(w);
    const QRect area = host->contentsRect();
    const int bodyH = d_body->heightForWidth(w - marginsW);
    d_body_area->setFixedHeight(bodyH);
    if (layout())
        layout()->activate();
    adjustSize();
    const int tooHigh = height() - (area.height() - 30 - 14);
    if (tooHigh > 0) {
        d_body_area->setFixedHeight(qMax(40, bodyH - tooHigh));
        if (layout())
            layout()->activate();
        adjustSize();
    }
    // Bottom-left of the window content, clear of the frame; the canvas stays visible above.
    const int x = area.left() + 14;
    const int y = qMax(area.top() + 30, area.bottom() - height() - 14);
    move(x, y);
}

bool FirstRunGuideCard::eventFilter(QObject *watched, QEvent *event)
{
    if (event && isVisible() && d_graph
        && (event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::MouseButtonDblClick
            || event->type() == QEvent::Wheel
            || (event->type() == QEvent::KeyPress
                && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape))) {
        auto *w = qobject_cast<QWidget *>(watched);
        const bool onGraph = w && (w == d_graph || d_graph->isAncestorOf(w));
        const bool onCard = w && (w == this || isAncestorOf(w));
        if (onGraph && !onCard) {
            // Deferred: closing (and deleting) the card inside another widget's event delivery
            // must not disturb that delivery.
            QTimer::singleShot(0, this, [this]() {
                if (isVisible())
                    closeCard();
            });
        }
    }
    if (event && (event->type() == QEvent::Resize || event->type() == QEvent::Show)
        && watched == qobject_cast<MultiLayer *>(parent())) {
        reposition();
        raise();
    }
    return QFrame::eventFilter(watched, event);
}
