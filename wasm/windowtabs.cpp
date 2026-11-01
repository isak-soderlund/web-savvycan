#include "windowtabs.h"
#include "theme.h"

#include <QAbstractButton>
#include <QAccessible>
#include <QAccessibleWidget>
#include <QApplication>
#include <QColorDialog>
#include <QDialog>
#include <QErrorMessage>
#include <QFileDialog>
#include <QFontDialog>
#include <QHash>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QShortcut>
#include <QVBoxLayout>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QProgressDialog>
#include <QScrollArea>
#include <QStackedLayout>
#include <QStyle>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QWindow>
#include <QWizard>

#include <algorithm>
#include <emscripten.h>

// The row: the menu bar, kRowHeight high (the page's bar takes its height from savvycanTopBar.height). The tabs fill
// it from kTabTop down and join the content below; the menus' text is centred on the tabs' text.
static constexpr int kRowHeight = 34;
static constexpr int kTabTop = 5;
static constexpr int kTabsGap = 17;      // after the last menu (a divider in the middle)
static constexpr int kTabMax = 220;      // a tab's width with room to spare (Chrome's are ~240)
static constexpr int kTabMin = 84;       // the smallest a tool tab gets before the bar scrolls (icon + elided title)
static constexpr int kListButton = 28;   // the tab list's button at the bar's end
static constexpr int kScroller = 26;     // each of the bar's two scroll arrows (QTabBar::scroller in restyle())
static constexpr int kNarrowPage = 900;  // below this the page says the tool is made for a computer's screen

// The window's own state on the page (window.savvycanTopBar) and its "savvycan-topbar" event, read by the website's
// bar; setReserve(px) is the page's answer: the width its texts take at the row's right end.
EM_JS(void, wsc_topbar_publish, (int height, int tabTop, int left, int natural, int right), {
    const bar = window.savvycanTopBar || (window.savvycanTopBar = {
        setReserve: (px) => _wsc_topbar_set_reserve(Math.max(0, px | 0)),
    });
    Object.assign(bar, { height, tabTop, tabsLeft: left, tabsNatural: natural, tabsRight: right });
    window.dispatchEvent(new CustomEvent('savvycan-topbar', { detail: { height, tabTop, tabsLeft: left, tabsNatural: natural, tabsRight: right } }));
});

namespace {

// A window in a tab, for accessibility: a plain pane named by its title. A QDialog is a "dialog" there, which Qt's
// browser accessibility makes an HTML <dialog> element: shown as a window that is fine, inside the main window it is a
// closed <dialog> and everything in it is out of the accessibility tree (no screen reader, no test by role).
QAccessibleInterface *tabAccessible(const QString &, QObject *object)
{
    QWidget *w = qobject_cast<QWidget *>(object);
    if (w && w->property("webSavvyCanTab").toBool())
        return new QAccessibleWidget(w, QAccessible::Pane, w->windowTitle());
    return nullptr;
}

struct Colors
{
    QColor strip, active, hover, text, textActive, separator, closeHover;
};

// From the theme's palette: the active tab is the window colour (it joins the content), the strip a shade darker.
Colors colors(const QPalette &pal)
{
    const bool dark = Theme::isDark();
    Colors c;
    c.active = pal.color(QPalette::Window);
    c.strip = dark ? c.active.darker(140) : c.active.darker(109);
    c.hover = QColor((c.strip.red() + c.active.red()) / 2, (c.strip.green() + c.active.green()) / 2,
                     (c.strip.blue() + c.active.blue()) / 2);
    c.textActive = pal.color(QPalette::WindowText);
    c.text = c.textActive;
    c.text.setAlpha(dark ? 165 : 175);
    c.separator = dark ? c.strip.lighter(165) : c.strip.darker(118);
    c.closeHover = dark ? QColor(255, 255, 255, 36) : QColor(0, 0, 0, 26);
    return c;
}

// A tab's name: the window's title, or the name of its menu entry where the title says less (short names fit more
// tabs). A window may set its own with the property "webSavvyCanTabTitle".
QString tabName(const QWidget *w)
{
    // the names of the menu entries that open them (usability study: "File Comparator" was File Comparison, ...)
    static const QHash<QString, QString> names = {
        {QStringLiteral("GraphingWindow"), QApplication::translate("WindowTabs", "Graph")},
        {QStringLiteral("FrameInfoWindow"), QApplication::translate("WindowTabs", "Frame Data Analysis")},
        {QStringLiteral("ConnectionWindow"), QApplication::translate("WindowTabs", "Connection")},
        {QStringLiteral("MainSettingsDialog"), QApplication::translate("WindowTabs", "Preferences")},
        {QStringLiteral("FileComparatorWindow"), QApplication::translate("WindowTabs", "File Comparison")},
        {QStringLiteral("DBCComparatorWindow"), QApplication::translate("WindowTabs", "DBC Comparison")},
        {QStringLiteral("BisectWindow"), QApplication::translate("WindowTabs", "Capture Bisector")},
        {QStringLiteral("RangeStateWindow"), QApplication::translate("WindowTabs", "Range State")},
        {QStringLiteral("DiscreteStateWindow"), QApplication::translate("WindowTabs", "Single/Multi State")},
        {QStringLiteral("DBCMainEditor"), QApplication::translate("WindowTabs", "DBC Editor")},
    };
    const QString own = w->property("webSavvyCanTabTitle").toString();
    if (!own.isEmpty()) return own;
    const QString named = names.value(QString::fromLatin1(w->metaObject()->className()));
    return named.isEmpty() ? w->windowTitle().remove(QStringLiteral("[*]")).trimmed() : named;
}

// A small icon per tool (a tab narrowed to its minimum still says which tool it is): a rounded square in the tool's
// group colour (graphs blue, RE tools orange, DBC green, the rest grey) with a two-letter mark.
QIcon tabIcon(const QWidget *w)
{
    struct Mark { const char *cls; const char *text; QRgb color; };
    static const Mark marks[] = {
        {"GraphingWindow", "Gr", 0x2f6fd6}, {"TemporalGraphWindow", "Tg", 0x2f6fd6}, {"FrameInfoWindow", "Fd", 0x2f6fd6},
        {"SnifferWindow", "Sn", 0xd9822b}, {"FlowViewWindow", "Fv", 0xd9822b}, {"RangeStateWindow", "Rs", 0xd9822b},
        {"DiscreteStateWindow", "Ss", 0xd9822b}, {"BisectWindow", "Bi", 0xd9822b}, {"FileComparatorWindow", "Fc", 0xd9822b},
        {"DBCComparatorWindow", "Dc", 0x2e9d5b}, {"SearchWindow", "Fs", 0xd9822b}, {"SignalViewerWindow", "Sv", 0x2e9d5b},
        {"DBCLoadSaveWindow", "Db", 0x2e9d5b}, {"DBCMainEditor", "De", 0x2e9d5b}, {"DBCMessageEditor", "De", 0x2e9d5b},
        {"DBCSignalEditor", "De", 0x2e9d5b}, {"DBCNodeEditor", "De", 0x2e9d5b},
        {"ConnectionWindow", "Co", 0x6b7280}, {"MainSettingsDialog", "Pr", 0x6b7280}, {"HelpWindow", "?", 0x6b7280},
    };
    static QHash<QString, QIcon> cache;
    const QString cls = QString::fromLatin1(w->metaObject()->className());
    if (auto it = cache.find(cls); it != cache.end()) return *it;
    QString text = cls.left(2);
    QColor color(0x6b7280);
    for (const Mark &m : marks)
        if (cls == QLatin1String(m.cls)) { text = QString::fromLatin1(m.text); color = QColor(m.color); }
    QIcon icon;
    for (int scale : {1, 2}) {
        QPixmap pm(16 * scale, 16 * scale);
        pm.setDevicePixelRatio(scale);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(0.5, 0.5, 15, 15), 4, 4);
        QFont f = p.font();
        f.setPixelSize(9);
        f.setBold(true);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(QRectF(0, 0, 16, 16), Qt::AlignCenter, text);
        p.end();
        icon.addPixmap(pm);
    }
    cache.insert(cls, icon);
    return icon;
}

QString css(const QColor &c)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alphaF(), 0, 'f', 3);
}

// A tab's ×: drawn only on the current tab and the tab under the mouse (it keeps its room on the others, so titles
// don't move), with a round hover background.
class CloseButton : public QAbstractButton
{
public:
    explicit CloseButton(QWidget *parent) : QAbstractButton(parent)
    {
        setFixedSize(18, 18);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::ArrowCursor);
        setToolTip(QApplication::translate("WindowTabs", "Close tab"));
        setAccessibleName(QApplication::translate("WindowTabs", "Close tab"));
        setAttribute(Qt::WA_Hover);
    }
    void setShown(bool on)
    {
        if (on != shown) { shown = on; update(); }
    }
    void setColors(const QColor &fg, const QColor &hover)
    {
        this->fg = fg;
        this->hoverBg = hover;
        update();
    }
    QSize sizeHint() const override { return {18, 18}; }
    bool shown = false;

protected:
    void paintEvent(QPaintEvent *) override
    {
        const bool hot = underMouse();
        if (!shown && !hot) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (hot) {
            p.setPen(Qt::NoPen);
            p.setBrush(hoverBg);
            p.drawEllipse(rect().adjusted(1, 1, -1, -1));
        }
        p.setPen(QPen(fg, 1.5, Qt::SolidLine, Qt::RoundCap));
        const QRectF r = QRectF(rect()).adjusted(5.5, 5.5, -5.5, -5.5);
        p.drawLine(r.topLeft(), r.bottomRight());
        p.drawLine(r.topRight(), r.bottomLeft());
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    QColor fg, hoverBg;
};

class Host;

// A tab bar: widths between kTabMin and kTabMax, Chrome's thin separators between tabs that aren't current or
// hovered, the hovered tab tracked for the close buttons. Two of them: the pinned one with the main screen's tab
// alone (always in view, as Chrome's pinned tabs), and the tools' one, which scrolls when crowded.
class TabStrip : public QTabBar
{
public:
    TabStrip(Host *host, QWidget *parent) : QTabBar(parent), host(host)
    {
        setMouseTracking(true);
        setAttribute(Qt::WA_Hover);
    }
    int hovered = -1;
    QColor separator;
    bool pinned = false;   // the main screen's strip
    bool lead = false;     // a separator at its left edge (after the pinned tab)
    int limit = 0;   // crowded: every tool tab this wide (as Chrome's, all equal), 0 = each its own width
    int naturalWidth() const
    {
        int w = 0;
        for (int i = 0; i < count(); i++) w += ownWidth(i);
        return w;
    }
    // a tab's width with room to spare: its title, between 120 and kTabMax (the main screen's tab: its title)
    // (the same with or without its close button: a crowded bar drops the buttons of tabs in the background, and a
    // width that changed with them made the bar flip between crowded and not, forever)
    int ownWidth(int index) const
    {
        int w = QTabBar::tabSizeHint(index).width();
        if (!pinned && !tabButton(index, QTabBar::RightSide)) w += 22;   // the close button and its spacing
        return qBound(pinned ? 72 : 120, w, kTabMax);
    }
    // the tabs in `room`: of equal width when they don't fit at their own, at least kTabMin (then it scrolls)
    void fit(int room)
    {
        int l = 0;
        if (!pinned && count() > 0 && naturalWidth() > room)
            l = qMax(kTabMin, room / count());
        limit = l;
    }
    // The tabs laid out again for the bar's width now and the current tab scrolled into view (QTabBar caches the
    // sizes and its scroll offset until a tab changes: a bar that grew kept two tabs scrolled under the pinned one
    // while room was free, and painted the old current tab; usability study M1/M2). QTabBar's refresh() does it:
    // setElideMode() calls it.
    void relayout() { setElideMode(elideMode()); update(); }

protected:
    QSize tabSizeHint(int index) const override
    {
        const int w = limit > 0 ? limit : ownWidth(index);
        return {w, kRowHeight - kTabTop};
    }
    QSize minimumTabSizeHint(int index) const override { return tabSizeHint(index); }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        QTabBar::mouseMoveEvent(e);
        setHovered(tabAt(e->position().toPoint()));
    }
    void mouseReleaseEvent(QMouseEvent *e) override;   // a middle click closes the tab (as Chrome)
    // The wheel doesn't scroll the bar by pixels (that left a part of a tab at the bar's left edge): it brings the
    // next or previous tab into view, a whole tab at a time, as the arrows do
    void wheelEvent(QWheelEvent *e) override
    {
        e->accept();
        const QPoint a = e->angleDelta().isNull() ? e->pixelDelta() : e->angleDelta();
        const int d = a.y() != 0 ? a.y() : a.x();
        if (pinned || d == 0 || count() == 0) return;
        // the arrows' own buttons do the stepping (QTabBar's scroll buttons, by their object names)
        auto *b = findChild<QToolButton *>(d > 0 ? QStringLiteral("ScrollLeftButton") : QStringLiteral("ScrollRightButton"),
                                           Qt::FindDirectChildrenOnly);
        if (b && b->isEnabled()) b->click();
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::MiddleButton && !pinned) {   // a middle click closes the tab (as Chrome); QTabBar ignores it
            e->accept();
            const int i = tabAt(e->position().toPoint());
            if (i >= 0) middlePressed = i;
            return;
        }
        QTabBar::mousePressEvent(e);
    }
    int middlePressed = -1;
public:
    // the width the tabs scroll in: up to the leftmost arrow when the arrows show (they sit at the bar's end), 0 when not
    int scrollAreaWidth() const
    {
        int x = -1;
        for (QToolButton *b : findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly))
            if (b->isVisible()) x = x < 0 ? b->x() : qMin(x, b->x());
        return qMax(0, x);
    }

protected:
    void leaveEvent(QEvent *e) override
    {
        QTabBar::leaveEvent(e);
        setHovered(-1);
    }
    void paintEvent(QPaintEvent *e) override;
    void setHovered(int index);

private:
    Host *host;
};

class Host : public QObject
{
public:
    explicit Host(QMainWindow *main);

    // A window in the main window: its scroll area (the page in the stack, for a tool larger than the page).
    struct Page
    {
        QWidget *tool = nullptr;
        QScrollArea *page = nullptr;
        CloseButton *close = nullptr;
        int number = 1;        // "Data Graphing 2": the second open window of that title
        bool open = false;     // has a tab
    };

    QMainWindow *main;
    QMenuBar *menu;
    TabStrip *pin;             // the main screen's tab (logical tab 0)
    TabStrip *bar;             // the tools' tabs (logical tab i = bar's i - 1)
    int current = 0;           // the logical tab in front
    QWidget *divider;          // between the menus and the tabs
    QStackedLayout *stack;
    QWidget *mainPage;
    QList<Page *> pages;       // every window moved into the main window, open or closed (kept for a reopen)
    QList<Page *> tabs;        // tab i + 1 (tab 0 is the main screen)
    bool busy = false;         // the host itself shows, hides or moves a window
    QWidget *adopting = nullptr;
    int reserve = 0;           // the page's texts at the row's right end
    int published[5] = {-1, -1, -1, -1, -1};
    int laidOut[5] = {-1, -1, -1, -1, -1};
    int scrollTrim = 0;        // px off the bar so the scrolled tabs' area is whole tabs wide
    int trimFor = -1;          // the bar's width scrollTrim was found for

    Page *pageOf(QObject *o) const
    {
        for (Page *p : pages)
            if (p->tool == o) return p;
        return nullptr;
    }
    int tabOf(const Page *p) const { return p && p->open ? int(tabs.indexOf(const_cast<Page *>(p))) + 1 : -1; }
    int count() const { return 1 + bar->count(); }
    QRect tabRect(int index) const   // in the menu bar (= the page: the row is at the top)
    {
        return index == 0 ? pin->tabRect(0).translated(pin->pos()) : bar->tabRect(index - 1).translated(bar->pos());
    }

    bool eventFilter(QObject *o, QEvent *e) override;
    bool isCandidate(QWidget *w) const;
    void adopt(QWidget *w);
    void openTab(Page *p);
    void closedByApp(Page *p);
    void destroyed(QObject *o);
    void select(int index);
    bool closeTab(int index);
    QString title(const Page *p) const;
    void retitle(Page *p);
    void restyle();
    void layoutBar();
    void updateCloseButtons();
    void keepModalInFront();
    QToolButton *listButton = nullptr;   // the tab list (every tab, as Chrome's tab search)
    QLabel *narrowNotice = nullptr;      // the page is too narrow for this tool
    void showTabList();
    void step(int delta);
    void fitModal(QWidget *dialog);
};

Host *g_host = nullptr;

void TabStrip::setHovered(int index)
{
    if (index == hovered) return;
    hovered = index;
    host->updateCloseButtons();
    update();
}

void TabStrip::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::MiddleButton && !pinned) {
        const int i = tabAt(e->position().toPoint());
        const int pressed = middlePressed;
        middlePressed = -1;
        if (i >= 0 && (i == pressed || pressed < 0)) host->closeTab(i + 1);
        return;
    }
    QTabBar::mouseReleaseEvent(e);
}

void TabStrip::paintEvent(QPaintEvent *e)
{
    QTabBar::paintEvent(e);
    QPainter p(this);
    p.setPen(QPen(separator, 1));
    const int cur = property("idle").toBool() ? -1 : currentIndex();
    if (lead && cur != 0 && hovered != 0 && count() > 0) p.drawLine(0, tabRect(0).top() + 8, 0, tabRect(0).bottom() - 6);
    for (int i = 0; i + 1 < count(); i++) {
        if (i == cur || i + 1 == cur || i == hovered || i + 1 == hovered) continue;
        const QRect r = tabRect(i);
        if (!r.isValid() || r.right() > width()) continue;
        p.drawLine(r.right(), r.top() + 8, r.right(), r.bottom() - 6);
    }
}

Host::Host(QMainWindow *main) : QObject(main), main(main)
{
    menu = qobject_cast<QMenuBar *>(main->menuWidget());
    mainPage = main->takeCentralWidget();
    QWidget *area = new QWidget(main);
    area->setObjectName(QStringLiteral("webSavvyCanTabArea"));
    auto *column = new QVBoxLayout(area);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    // a phone or a narrow window: say what this is (usability study M11)
    narrowNotice = new QLabel(QApplication::translate("WindowTabs",
        "SavvyCAN is a desktop tool: it needs a computer's screen (a window at least 900 px wide). The tabs list: \u2304 at the top."));
    narrowNotice->setWordWrap(true);
    narrowNotice->setMargin(6);
    narrowNotice->setObjectName(QStringLiteral("webSavvyCanNarrowNotice"));
    narrowNotice->setStyleSheet(QStringLiteral("QLabel { background: #fff3cd; color: #5c4400; font-weight: bold; }"));
    narrowNotice->hide();
    column->addWidget(narrowNotice);
    QWidget *stackHost = new QWidget(area);
    column->addWidget(stackHost, 1);
    stack = new QStackedLayout(stackHost);
    stack->setStackingMode(QStackedLayout::StackAll);   // a background tab is covered, not hidden (windowtabs.h)
    stack->addWidget(mainPage);
    // Opaque pages: Qt then doesn't paint what a page covers (the windows in the tabs behind keep updating)
    mainPage->setAutoFillBackground(true);
    main->setCentralWidget(area);

    divider = new QWidget(menu);
    divider->setAutoFillBackground(true);
    pin = new TabStrip(this, menu);
    bar = new TabStrip(this, menu);
    pin->pinned = true;
    bar->lead = true;
    for (TabStrip *t : {pin, bar}) {
        t->setDrawBase(false);
        t->setExpanding(false);
        t->setDocumentMode(true);
        t->setElideMode(Qt::ElideRight);
        t->setUsesScrollButtons(true);
        t->setFocusPolicy(Qt::NoFocus);
    }
    pin->setObjectName(QStringLiteral("webSavvyCanMainTab"));
    bar->setObjectName(QStringLiteral("webSavvyCanTabs"));
    pin->addTab(QApplication::translate("WindowTabs", "Frames"));
    listButton = new QToolButton(menu);
    listButton->setObjectName(QStringLiteral("webSavvyCanTabList"));
    listButton->setText(QStringLiteral("\u2304"));
    listButton->setToolTip(QApplication::translate("WindowTabs", "All tabs (Alt+Shift+Left/Right switches tabs)"));
    listButton->setAccessibleName(QApplication::translate("WindowTabs", "All tabs"));
    listButton->setFocusPolicy(Qt::NoFocus);
    listButton->setAutoRaise(true);
    connect(listButton, &QToolButton::clicked, this, [this] { showTabList(); });
    listButton->show();
    // keyboard (eventFilter): Alt+Shift+Left/Right, Alt+Shift+W. Chrome keeps Ctrl+Tab, Ctrl+PageUp/Down and Ctrl+W
    // for its own tabs (a page can't have them).
    pin->setTabToolTip(0, QApplication::translate("WindowTabs", "SavvyCAN's main screen: the frames"));
    // a click on a tab (also on the tools' current one while the main screen is in front)
    connect(pin, &QTabBar::tabBarClicked, this, [this](int) { select(0); });
    connect(bar, &QTabBar::tabBarClicked, this, [this](int i) { if (i >= 0) select(i + 1); });
    menu->setFixedHeight(kRowHeight);
    menu->installEventFilter(this);
    qApp->installEventFilter(this);
    QAccessible::installFactory(tabAccessible);
    connect(Theme::instance(), &Theme::changed, this, [this] {
        restyle();
        // the row painted in the new theme at once (usability study m4: it kept the old colours until the next click;
        // the palette reaches the widgets a moment after the change)
        QTimer::singleShot(0, this, [this] {
            restyle();
            for (QWidget *w : {static_cast<QWidget *>(menu), static_cast<QWidget *>(pin), static_cast<QWidget *>(bar),
                               static_cast<QWidget *>(listButton), divider})
                w->update();
            this->main->update();
        });
    });
    // A modal dialog stays in front until it is closed (owner 2026-11-01: a click beside Add New Graph sent it behind
    // the main window, which fills the page: gone, with what was typed in it). Qt's browser windows raise the window
    // clicked, also one a modal dialog blocks; the dialog is raised again straight after.
    connect(qApp, &QGuiApplication::focusWindowChanged, this, [this] { keepModalInFront(); });
    restyle();
    pin->show();
    bar->show();
    divider->show();
    QTimer::singleShot(0, this, [this] { layoutBar(); });
}

// A window that gets a tab: a non-modal top-level window or dialog. Modal dialogs, message boxes, progress dialogs and
// Qt's standard dialogs are short questions: they stay dialogs over the current tab.
bool Host::isCandidate(QWidget *w) const
{
    if (w == main || !w->isWindow() || pageOf(w)) return false;
    const Qt::WindowType type = w->windowType();
    if (type != Qt::Window && type != Qt::Dialog) return false;
    if (w->isModal() || w->testAttribute(Qt::WA_DontShowOnScreen)) return false;
    if (qobject_cast<QMessageBox *>(w) || qobject_cast<QProgressDialog *>(w) || qobject_cast<QFileDialog *>(w)
        || qobject_cast<QInputDialog *>(w) || qobject_cast<QColorDialog *>(w) || qobject_cast<QFontDialog *>(w)
        || qobject_cast<QErrorMessage *>(w) || qobject_cast<QWizard *>(w))
        return false;
    return !w->property("webSavvyCanFloating").toBool();   // a window may opt out
}

bool Host::eventFilter(QObject *o, QEvent *e)
{
    switch (e->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::TouchBegin:
    case QEvent::ZOrderChange:
    case QEvent::WindowActivate:
        // a press or a raise anywhere while a modal dialog is open: the dialog back in front
        if (QApplication::activeModalWidget()) QTimer::singleShot(0, this, [this] { keepModalInFront(); });
        break;
    case QEvent::Show:
        if (o == adopting) return true;   // its showEvent ran when it was shown; not again while it moves in
        if (o->isWidgetType() && static_cast<QWidget *>(o)->isWindow() && static_cast<QWidget *>(o)->isModal()) {
            QPointer<QWidget> d(static_cast<QWidget *>(o));
            QTimer::singleShot(0, this, [this, d] { if (d) fitModal(d); });
        }
        if (o->isWidgetType()) {
            QWidget *w = static_cast<QWidget *>(o);
            if (w->isWindow() && isCandidate(w)) {
                // Moved in from the event loop (not inside its own show()); unseen until then.
                if (QWindow *h = w->windowHandle()) h->setOpacity(0);
                QPointer<QWidget> p(w);
                QTimer::singleShot(0, this, [this, p] { if (p) adopt(p); });
            }
        }
        break;
    case QEvent::Hide:
        if (o == adopting) return true;
        break;
    case QEvent::ShowToParent:   // the app shows a window whose tab was closed: a tab again
        if (!busy)
            if (Page *p = pageOf(o); p && !p->open) {
                QPointer<QWidget> tool(p->tool);
                QTimer::singleShot(0, this, [this, tool] {
                    if (Page *q = tool ? pageOf(tool) : nullptr; q && !q->open && !tool->isHidden()) openTab(q);
                });
            }
        break;
    case QEvent::HideToParent:   // the app closed or hid it (its own close button, Escape in SavvyCAN, done())
        if (!busy)
            if (Page *p = pageOf(o); p && p->open) closedByApp(p);
        break;
    case QEvent::WindowTitleChange:
        if (Page *p = pageOf(o)) retitle(p);
        break;
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress: {
        // the tabs' keys, whichever widget has the focus (a line edit would take Alt+Shift+arrows as text keys); not
        // while a modal dialog is open
        auto *k = static_cast<QKeyEvent *>(e);
        const Qt::KeyboardModifiers mods = k->modifiers() & (Qt::AltModifier | Qt::ShiftModifier | Qt::ControlModifier | Qt::MetaModifier);
        if (mods == (Qt::AltModifier | Qt::ShiftModifier) && !QApplication::activeModalWidget()
            && (k->key() == Qt::Key_Left || k->key() == Qt::Key_Right || k->key() == Qt::Key_W)) {
            if (e->type() == QEvent::ShortcutOverride) { e->accept(); return true; }   // the key press comes here next
            if (!k->isAutoRepeat() || k->key() != Qt::Key_W) {
                if (k->key() == Qt::Key_W) { if (current > 0) closeTab(current); }
                else step(k->key() == Qt::Key_Right ? 1 : -1);
            }
            return true;
        }
        // Escape would close a dialog-based tool (QDialog::reject): a stray key shouldn't close a tab.
        if (e->type() == QEvent::KeyPress && k->key() == Qt::Key_Escape && pageOf(o)) return true;
        break;
    }
    case QEvent::Resize:
    case QEvent::LayoutRequest:
        if (o == menu) layoutBar();
        break;
    default:
        break;
    }
    return QObject::eventFilter(o, e);
}

void Host::adopt(QWidget *w)
{
    if (!w->isWindow() || !w->isVisible() || w->isModal() || pageOf(w)) {
        if (QWindow *h = w->windowHandle()) h->setOpacity(1);
        return;
    }
    Page *p = new Page;
    p->tool = w;
    p->page = new QScrollArea;
    p->page->setFrameShape(QFrame::NoFrame);
    p->page->setAutoFillBackground(true);   // opaque: the pages it covers aren't painted
    p->page->setWidgetResizable(true);
    p->page->setBackgroundRole(QPalette::Window);
    p->page->viewport()->setBackgroundRole(QPalette::Window);
    p->page->viewport()->setAutoFillBackground(true);
    pages.append(p);

    // its accessible interface again, as a pane (tabAccessible): the old one (a dialog window) goes first
    w->setProperty("webSavvyCanTab", true);
    if (QAccessible::isActive()) {
        if (QAccessibleInterface *old = QAccessible::queryAccessibleInterface(w)) {
            QAccessibleEvent gone(w, QAccessible::ObjectDestroyed);
            QAccessible::updateAccessibility(&gone);
            QAccessible::deleteAccessibleInterface(QAccessible::uniqueId(old));
        }
    }

    busy = true;
    adopting = w;
    w->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);   // a window of a fixed size fills its tab
    w->setAutoFillBackground(true);
    w->setBackgroundRole(QPalette::Window);
    if (auto *d = qobject_cast<QDialog *>(w)) d->setSizeGripEnabled(false);   // no window corner to drag
    p->page->setWidget(w);   // a child now: no frame or title bar of its own (its platform window is gone)
    stack->addWidget(p->page);
    p->page->show();
    w->show();
    adopting = nullptr;
    busy = false;
    connect(w, &QObject::destroyed, this, [this](QObject *o) { destroyed(o); });
    openTab(p);
}

void Host::openTab(Page *p)
{
    // its number among the open windows of the same title
    const QString base = tabName(p->tool);
    QList<int> used;
    for (Page *t : tabs)
        if (tabName(t->tool) == base) used.append(t->number);
    p->number = 1;
    while (used.contains(p->number)) p->number++;

    busy = true;
    p->page->show();
    p->open = true;
    tabs.append(p);
    const int i = bar->addTab(tabIcon(p->tool), title(p));
    bar->setTabToolTip(i, p->tool->windowTitle().remove(QStringLiteral("[*]")).trimmed());
    p->close = new CloseButton(bar);
    QObject::connect(p->close, &QAbstractButton::clicked, this, [this, p] { closeTab(tabOf(p)); });
    bar->setTabButton(i, QTabBar::RightSide, p->close);
    busy = false;
    restyle();
    select(i + 1);
    layoutBar();
}

// The app closed the window itself: its tab goes (the window stays here, hidden, for a reopen).
void Host::closedByApp(Page *p)
{
    const int i = tabOf(p);
    const bool wasCurrent = i == current;
    busy = true;
    p->open = false;
    tabs.removeOne(p);
    bar->removeTab(i - 1);   // the close button goes with it
    p->close = nullptr;
    p->page->hide();
    busy = false;
    // Chrome's choice: the tab on the right, else the one on the left
    if (wasCurrent) select(qMin(i, count() - 1));
    else { if (current > i) current--; updateCloseButtons(); }
    layoutBar();
}

void Host::destroyed(QObject *o)
{
    for (int k = 0; k < pages.size(); k++) {
        Page *p = pages[k];
        if (p->tool != o) continue;
        if (p->open) {
            const int i = tabOf(p);
            const bool wasCurrent = i == current;
            busy = true;
            tabs.removeOne(p);
            bar->removeTab(i - 1);
            busy = false;
            if (wasCurrent) select(qMin(i, count() - 1));
            else if (current > i) current--;
        }
        p->page->takeWidget();   // being deleted already
        p->page->deleteLater();
        pages.removeAt(k);
        delete p;
        layoutBar();
        return;
    }
}

void Host::select(int index)
{
    if (index < 0 || index >= count()) return;
    busy = true;
    current = index;
    if (index > 0) bar->setCurrentIndex(index - 1);
    // the strip without the tab in front shows none as current
    for (TabStrip *t : {pin, bar}) {
        const bool idle = (t == pin) != (index == 0);
        if (t->property("idle").toBool() != idle) {
            t->setProperty("idle", idle);
            t->style()->unpolish(t);
            t->style()->polish(t);
        }
    }
    QWidget *target = index == 0 ? mainPage : tabs[index - 1]->page;
    stack->setCurrentWidget(target);   // raised above the other pages
    busy = false;
    // Only the page shown is in the accessibility tree (a screen reader, and the tests by role, see that tab alone;
    // the covered pages stay "visible" to Qt): Qt's browser accessibility makes a hidden object's element inert.
    if (QAccessible::isActive()) {
        for (int i = 0; i < count(); i++) {
            QWidget *page = i == 0 ? mainPage : tabs[i - 1]->page;
            QAccessibleEvent ev(page, i == index ? QAccessible::ObjectShow : QAccessible::ObjectHide);
            QAccessible::updateAccessibility(&ev);
        }
    }
    // The keyboard focus into the page shown, once, and only to a widget of that page: the focus chain runs through
    // every page (the others are covered, not hidden), and a focus moved to a covered page and back again made Qt's
    // browser accessibility pass it to and fro between the two forever (the page hung, 2026-10-30).
    QWidget *focusOn = index == 0 ? mainPage : tabs[index - 1]->tool;
    QWidget *f = focusOn->focusWidget();
    if (!f || !f->isVisible() || !focusOn->isAncestorOf(f)) {
        f = nullptr;
        for (QWidget *w = focusOn->nextInFocusChain(); w && w != focusOn; w = w->nextInFocusChain()) {
            if (!focusOn->isAncestorOf(w)) break;
            if (w->isVisible() && w->isEnabled() && (w->focusPolicy() & Qt::TabFocus)) { f = w; break; }
        }
    }
    if (f && !f->hasFocus()) f->setFocus(Qt::OtherFocusReason);
    updateCloseButtons();
    pin->update();
    bar->update();
    layoutBar();   // the current tab in view (also on a narrow page, where only it may fit)
}

// As SavvyCAN's close: the window's closeEvent decides (it may ask first); closedByApp follows from its hide.
bool Host::closeTab(int index)
{
    if (index < 1 || index >= count()) return false;
    Page *p = tabs[index - 1];
    QPointer<QWidget> tool(p->tool);
    const bool closed = tool->close();
    if (closed && tool && p->open) closedByApp(p);   // closed without a hide (a window that was hidden already)
    return closed;
}

QString Host::title(const Page *p) const
{
    QString t = tabName(p->tool);
    if (t.isEmpty()) t = QApplication::translate("WindowTabs", "Window");
    return p->number > 1 ? QStringLiteral("%1 %2").arg(t).arg(p->number) : t;
}

void Host::retitle(Page *p)
{
    if (const int i = tabOf(p); i > 0) {
        bar->setTabText(i - 1, title(p));
        bar->setTabToolTip(i - 1, p->tool->windowTitle().remove(QStringLiteral("[*]")).trimmed());
        layoutBar();
    }
}

void Host::restyle()
{
    const Colors c = colors(main->palette());
    // the menus as high as the tabs (an item taller than the row's inside would go into the ">>" extension)
    const int itemPadding = qMax(1, (kRowHeight - kTabTop - menu->fontMetrics().height()) / 2);
    menu->setStyleSheet(QStringLiteral(
        "QMenuBar { background: %1; padding: %2px 0 0 4px; border: none; }"
        "QMenuBar::item { background: transparent; color: %3; padding: %5px 9px; border-radius: 6px; }"
        "QMenuBar::item:selected, QMenuBar::item:pressed { background: %4; }")
                            .arg(css(c.strip)).arg(kTabTop).arg(css(c.textActive), css(c.hover))
                            .arg(itemPadding));
    const QString strips = QStringLiteral(
        "QTabBar { background: transparent; border: none; }"
        "QTabBar::tab { background: transparent; color: %1; border: none; margin: 0 1px 0 0; padding: 0 6px 0 12px;"
        " border-top-left-radius: 9px; border-top-right-radius: 9px; }"
        "QTabBar#webSavvyCanMainTab::tab { padding: 0 14px; }"
        "QTabBar::tab:hover { background: %2; color: %3; }"
        "QTabBar::tab:selected { background: %4; color: %3; }"
        "QTabBar[idle=\"true\"]::tab:selected { background: transparent; color: %1; }"
        "QTabBar[idle=\"true\"]::tab:selected:hover { background: %2; color: %3; }"
        "QTabBar QToolButton { background: %5; border: none; border-radius: 6px; margin: 4px 1px; }"
        "QTabBar QToolButton:hover { background: %2; }"
        "QTabBar::scroller { width: %6px; }"
        "QTabBar::tear { image: none; width: 0; border: none; }")
                           .arg(css(c.text), css(c.hover), css(c.textActive), css(c.active), css(c.strip))
                           .arg(kScroller);
    for (TabStrip *t : {pin, bar}) {
        t->setStyleSheet(strips);
        t->separator = c.separator;
        t->update();
    }
    QPalette dp = divider->palette();
    dp.setColor(QPalette::Window, c.separator);
    divider->setPalette(dp);
    for (Page *p : tabs)
        if (p->close) p->close->setColors(c.textActive, c.closeHover);
    bar->update();
}

// Every tab in a menu (the current one checked): a click selects it.
void Host::showTabList()
{
    QMenu menuList(main);
    for (int i = 0; i < count(); i++) {
        QAction *a = menuList.addAction(i == 0 ? pin->tabIcon(0) : bar->tabIcon(i - 1),
                                        i == 0 ? pin->tabText(0) : bar->tabText(i - 1));
        a->setCheckable(true);
        a->setChecked(i == current);
        a->setData(i);
    }
    if (QAction *a = menuList.exec(listButton->mapToGlobal(QPoint(0, listButton->height()))))
        select(a->data().toInt());
}

void Host::step(int delta)
{
    if (count() > 1) select((current + delta + count()) % count());
}

// The modal dialog in front of every other window (and the keyboard in it): never behind the main window or a tab.
void Host::keepModalInFront()
{
    QWidget *m = QApplication::activeModalWidget();
    if (!m || !m->isVisible()) return;
    QWindow *h = m->windowHandle();
    if (!h) return;
    // every window that is open above it (a popup of the dialog, a message box it opened) stays: only the main
    // window and the dialog's own parent windows are under it
    if (QGuiApplication::focusWindow() != h) {
        QWindow *f = QGuiApplication::focusWindow();
        const bool ownChild = f && f->transientParent() == h;
        if (!ownChild) {
            h->raise();
            m->activateWindow();
            h->requestActivate();
        }
    }
}

// A modal dialog within the page: at most the page's size (its own scroll area, if it has one, takes the rest), and
// where it can be seen whole: its title bar never above the page, its buttons never below it (usability study M5).
void Host::fitModal(QWidget *d)
{
    const QSize page = main->size();
    QSize s = d->size();
    if (s.height() > page.height() - 8 || s.width() > page.width() - 8) {
        d->setMaximumSize(QSize(qMax(200, page.width() - 8), qMax(200, page.height() - 8)));
        d->resize(qMin(s.width(), d->maximumWidth()), qMin(s.height(), d->maximumHeight()));
    }
    // frame included (the title bar): moved only as far as needed to be on the page
    QRect f = d->frameGeometry();
    QPoint at = f.topLeft();
    at.setX(qBound(0, at.x(), qMax(0, page.width() - f.width())));
    at.setY(qBound(0, at.y(), qMax(0, page.height() - f.height())));
    if (at != f.topLeft()) d->move(d->pos() + (at - f.topLeft()));
    // the keyboard into it (Enter = its default button, Escape = cancel): the page's focus stayed on the window below
    d->raise();
    d->activateWindow();
    if (QWindow *h = d->windowHandle()) h->requestActivate();
}

void Host::updateCloseButtons()
{
    // Crowded (tabs at their shared width): only the current and the hovered tab keep their close button's room, so
    // the others show more of their title (usability study M10: at 84 px a tab showed its icon and "..." only)
    const bool crowded = bar->limit > 0;
    for (int i = 0; i < bar->count() && i < tabs.size(); i++) {
        Page *p = tabs[i];
        const bool shown = i + 1 == current || i == bar->hovered;
        QWidget *has = bar->tabButton(i, QTabBar::RightSide);
        if (p->close && crowded && !shown && has == p->close) {
            bar->setTabButton(i, QTabBar::RightSide, nullptr);
            p->close->hide();
        } else if (p->close && (!crowded || shown) && has != p->close) {
            bar->setTabButton(i, QTabBar::RightSide, p->close);
            p->close->show();
        }
        if (p->close) p->close->setShown(shown);
    }
    for (int i = 0; i < bar->count(); i++)
        if (auto *b = static_cast<CloseButton *>(bar->tabButton(i, QTabBar::RightSide)))
            b->setShown(i + 1 == current || i == bar->hovered);
    // the separator after the pinned tab: not beside the tab in front or a hovered one
    const bool lead = current > 1 && pin->hovered < 0;
    if (lead != bar->lead) { bar->lead = lead; bar->update(); }
}

// The bar after the menus, as wide as its tabs want, at most up to the page's texts (reserve).
void Host::layoutBar()
{
    int left = 4;
    for (QAction *a : menu->actions()) {
        if (!a->isVisible()) continue;
        const QRect r = menu->actionGeometry(a);
        if (r.isValid() && !r.isEmpty()) left = qMax(left, r.right() + 1);
    }
    left += kTabsGap;
    int pinWidth = pin->naturalWidth();
    const int natural = pinWidth + bar->naturalWidth() + kListButton;
    int room = qMax(0, menu->width() - left - pinWidth - reserve - 8 - kListButton);
    // too narrow for the pinned tab and one more: while a tool is in front, its tab takes the pinned tab's place
    // (the current tab is always in view; the list button reaches the others)
    const bool narrow = room < kTabMin && bar->count() > 0 && current > 0;
    pin->setVisible(!narrow);
    bar->setUsesScrollButtons(!narrow);   // no room for the arrows next to one tab: the tab list reaches the others
    if (narrow) { room += pinWidth; pinWidth = 0; }
    pin->setGeometry(left, kTabTop, pinWidth, kRowHeight - kTabTop);
    bar->fit(room);
    int barWidth = qMax(0, qMin(bar->limit > 0 ? bar->count() * bar->limit : bar->naturalWidth(), qMax(room, narrow ? kTabMin : 0)));
    // Scrolling (the tabs at their smallest still don't fit): the tabs' area beside the two arrows (at the bar's end)
    // is a whole number of tabs wide. QTabBar scrolls a tab into view by aligning its edge with the area's edge, so
    // the first tab in view then starts exactly at the bar's left edge, right of the pinned Frames tab: never a
    // part of a tab there that looked as if it came from under Frames (coordinator 2026-11-01).
    if (!narrow && bar->limit > 0 && bar->count() * bar->limit > barWidth && barWidth > 2 * kScroller + bar->limit)
        barWidth = 2 * kScroller + ((barWidth - 2 * kScroller) / bar->limit) * bar->limit;
    // a phone: no room after the menus even for one tab: the tab in front covers the menus' right end (it stays in
    // the page; the menus it covers are reachable again from the Frames tab)
    const int listW = bar->count() > 0 ? kListButton : 0;
    if (left + pinWidth + barWidth + listW > menu->width())
        left = qMax(4, menu->width() - pinWidth - barWidth - listW - 4);
    pin->setGeometry(left, kTabTop, pinWidth, kRowHeight - kTabTop);
    pin->raise();
    // only while the tabs scroll (they don't all fit at their smallest), and found again whenever the bar's width,
    // its tabs or the current one change
    const bool scrolls = !narrow && bar->limit > 0 && bar->count() * bar->limit > barWidth;
    if (!scrolls || scrollTrim >= barWidth || barWidth != trimFor) scrollTrim = 0;
    trimFor = barWidth;
    bar->setGeometry(left + pinWidth, kTabTop, barWidth - scrollTrim, kRowHeight - kTabTop);
    bar->raise();
    listButton->raise();
    // laid out again when anything that moves the tabs changed (not on every call: refresh() asks the menu bar for a
    // layout, which calls this again)
    const int sig[5] = {bar->count(), bar->limit, barWidth, current, bar->naturalWidth()};
    if (!std::equal(sig, sig + 5, laidOut)) {
        std::copy(sig, sig + 5, laidOut);
        bar->relayout();
        updateCloseButtons();   // crowded or not: which tabs keep a close button's room
    }
    // the tabs' area (left of the arrows, measured: the style decides their size) a whole number of tabs wide: the
    // bar a little narrower (trim), kept for the next layouts
    if (const int area = bar->scrollAreaWidth(); scrolls && area > 0) {
        if (area % bar->limit) {
            scrollTrim += area % bar->limit;
            bar->setGeometry(bar->x(), kTabTop, qMax(0, barWidth - scrollTrim), kRowHeight - kTabTop);
            bar->relayout();
        }
    } else if (scrollTrim) {
        scrollTrim = 0;
        bar->setGeometry(bar->x(), kTabTop, barWidth, kRowHeight - kTabTop);
    }
    if (current > 0 && bar->currentIndex() != current - 1) bar->setCurrentIndex(current - 1);
    pin->update();
    listButton->setGeometry(left + pinWidth + bar->width() + 2, kTabTop + 3, kListButton - 4, kRowHeight - kTabTop - 6);
    listButton->setVisible(bar->count() > 0);
    const int width = pinWidth + barWidth + (bar->count() > 0 ? kListButton : 0);
    narrowNotice->setVisible(main->width() < kNarrowPage);
    divider->setGeometry(left - kTabsGap / 2 - 1, kTabTop + 7, 1, kRowHeight - kTabTop - 12);
    const int now[5] = {menu->height(), kTabTop, left, natural, left + width};
    if (!std::equal(now, now + 5, published)) {
        std::copy(now, now + 5, published);
        wsc_topbar_publish(now[0], now[1], now[2], now[3], now[4]);
    }
}

} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void wsc_topbar_set_reserve(int px)
{
    if (!g_host || g_host->reserve == px) return;
    g_host->reserve = px;
    g_host->layoutBar();
}

void WindowTabs::install(QMainWindow *main)
{
    if (!g_host && main && qobject_cast<QMenuBar *>(main->menuWidget())) g_host = new Host(main);
}

void WindowTabs::present(QWidget *window)
{
    if (!window) return;
    window->show();   // a closed tab comes back (ShowToParent); a new window gets its tab (Show)
    if (g_host)
        if (Host::Page *p = g_host->pageOf(window); p && p->open) g_host->select(g_host->tabOf(p));
    if (window->isWindow()) {
        window->raise();
        window->activateWindow();
    }
}

QList<QWidget *> WindowTabs::windows()
{
    QList<QWidget *> out;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (!g_host || w != g_host->main) out.append(w);
    if (g_host)
        for (Host::Page *p : g_host->pages) out.append(p->tool);
    return out;
}

bool WindowTabs::isOpen(QWidget *window)
{
    if (!window) return false;
    if (g_host)
        if (Host::Page *p = g_host->pageOf(window)) return p->open;
    return window->isVisible();
}

QJsonObject WindowTabs::state()
{
    QJsonObject o;
    if (!g_host) return o;
    Host *h = g_host;
    QJsonArray tabs;
    for (int i = 0; i < h->count(); i++) {
        const QRect r = h->tabRect(i);
        QJsonObject t;
        t.insert("title", i == 0 ? h->pin->tabText(0) : h->bar->tabText(i - 1));
        t.insert("current", i == h->current);
        t.insert("class", i == 0 ? QStringLiteral("MainWindow") : QString::fromLatin1(h->tabs[i - 1]->tool->metaObject()->className()));
        t.insert("closable", i > 0);
        t.insert("x", r.x());
        t.insert("y", r.y());
        t.insert("width", r.width());
        t.insert("height", r.height());
        t.insert("visible", i == 0 || (r.right() <= h->bar->geometry().right() && r.left() >= h->bar->geometry().left()));
        if (i > 0)
            if (auto *b = static_cast<CloseButton *>(h->bar->tabButton(i - 1, QTabBar::RightSide)))
                t.insert("closeShown", b->shown);
        tabs.append(t);
    }
    o.insert("tabs", tabs);
    o.insert("current", h->current);
    o.insert("rowHeight", h->menu->height());
    o.insert("barLeft", h->pin->x());
    o.insert("barWidth", h->bar->x() + h->bar->width() - h->pin->x());
    o.insert("natural", h->pin->naturalWidth() + h->bar->naturalWidth());
    o.insert("reserve", h->reserve);
    // the tab list's button (page coordinates: the menu bar is at the page's top left) and the narrow-page notice
    o.insert("listButton", QJsonObject{{"x", h->listButton->x()}, {"y", h->listButton->y()}, {"width", h->listButton->width()},
                                       {"height", h->listButton->height()}, {"visible", h->listButton->isVisible()}});
    o.insert("narrowNotice", h->narrowNotice->isVisible());
    o.insert("pinVisible", h->pin->isVisible());
    o.insert("hosted", int(h->pages.size()));
    // the page shown: the current tab's page is on top of the stack and fills the area
    QWidget *top = h->current == 0 ? h->mainPage : h->tabs[h->current - 1]->page;
    o.insert("pageWidth", top->width());
    o.insert("pageHeight", top->height());
    const QWidgetList tops = QApplication::topLevelWidgets();
    o.insert("topLevels", int(std::count_if(tops.begin(), tops.end(), [](QWidget *w) { return w->isVisible(); })));
    return o;
}

bool WindowTabs::selectTab(int index)
{
    if (!g_host || index < 0 || index >= g_host->count()) return false;
    g_host->select(index);
    return true;
}

bool WindowTabs::closeTab(int index)
{
    return g_host && g_host->closeTab(index);
}
