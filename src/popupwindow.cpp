#include "popupwindow.h"

#include "clipboardpage.h"
#include "emojipage.h"
#include "klipperstore.h"
#include "pasteinjector.h"
#include "symbolpage.h"

#include <LayerShellQt/Window>

#include <QApplication>
#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QScreen>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace
{
constexpr int PopupWidth = 360;
constexpr int PopupHeight = 460;
constexpr int ScreenGap = 8;
constexpr int FocusReturnMs = 120;
constexpr int DeactivateGraceMs = 60;

// Matched against each dot-separated part of the window class, lowercased, so
// "org.kde.konsole" matches "konsole" and "footage-editor" does not match "foot".
const QStringList DefaultTerminalClasses = {
    QStringLiteral("konsole"),       QStringLiteral("yakuake"),        QStringLiteral("alacritty"),
    QStringLiteral("kitty"),         QStringLiteral("foot"),           QStringLiteral("footclient"),
    QStringLiteral("wezterm"),       QStringLiteral("wezterm-gui"),    QStringLiteral("ghostty"),
    QStringLiteral("gnome-terminal"), QStringLiteral("gnome-terminal-server"), QStringLiteral("terminal"),
    QStringLiteral("console"),       QStringLiteral("kgx"),            QStringLiteral("ptyxis"),
    QStringLiteral("xfce4-terminal"), QStringLiteral("tilix"),         QStringLiteral("terminator"),
    QStringLiteral("rio"),           QStringLiteral("warp"),           QStringLiteral("tabby"),
    QStringLiteral("contour"),       QStringLiteral("cool-retro-term"),
};
}

PopupWindow::PopupWindow(KlipperStore *store, PinStore *pins, PasteInjector *injector)
    : m_store(store)
    , m_injector(injector)
{
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(PopupWidth, PopupHeight);

    QSettings settings(QStringLiteral("clipwin"), QStringLiteral("clipwin"));
    if (!settings.contains(QStringLiteral("terminalClasses"))) {
        settings.setValue(QStringLiteral("terminalClasses"), DefaultTerminalClasses);
    }
    m_terminalClasses = settings.value(QStringLiteral("terminalClasses")).toStringList();

    m_clipboard = new ClipboardPage(store, pins, this);
    m_emoji = new EmojiPage(this);
    m_symbols = new SymbolPage(this);

    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
    m_tabs->tabBar()->setExpanding(true); // Document mode turns this off by default.
    m_tabs->setFocusPolicy(Qt::NoFocus);
    m_tabs->addTab(m_clipboard, tr("Clipboard"));
    m_tabs->addTab(m_emoji, tr("Emoji"));
    m_tabs->addTab(m_symbols, tr("Symbols"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(m_tabs);

    connect(m_tabs, &QTabWidget::currentChanged, this, [this] {
        focusCurrentPage();
    });
    connect(m_clipboard, &ClipboardPage::picked, this, &PopupWindow::commit);
    connect(m_emoji, &EmojiPage::picked, this, &PopupWindow::commit);
    connect(m_symbols, &SymbolPage::picked, this, &PopupWindow::commit);

    if (QGuiApplication::platformName() == QLatin1String("wayland")) {
        winId(); // Creates the QWindow the layer-shell role attaches to.
        auto *layer = LayerShellQt::Window::get(windowHandle());
        layer->setScope(QStringLiteral("clipwin"));
        layer->setLayer(LayerShellQt::Window::LayerOverlay);
        layer->setAnchors({LayerShellQt::Window::AnchorTop, LayerShellQt::Window::AnchorLeft});
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
        layer->setExclusiveZone(-1); // Margins measured from the full output, ignoring panels.
    }
}

void PopupWindow::Show(int x, int y, const QString &activeWindowClass)
{
    if (isVisible()) {
        hide();
        return;
    }
    m_activeClass = activeWindowClass;
    m_store->reload();
    m_clipboard->reset();
    m_emoji->reset();
    m_symbols->reset();
    m_tabs->setCurrentIndex(0);
    place(x, y);
    show();
    if (windowHandle()) {
        windowHandle()->requestActivate();
    }
    focusCurrentPage();
}

void PopupWindow::setCurrentPage(int index)
{
    m_tabs->setCurrentIndex(index);
}

void PopupWindow::place(int x, int y)
{
    const QPoint cursor(x, y);
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    const QRect area = screen->geometry();
    const int left = std::clamp(x, area.left() + ScreenGap, std::max(area.left() + ScreenGap, area.left() + area.width() - PopupWidth - ScreenGap));
    const int top = std::clamp(y, area.top() + ScreenGap, std::max(area.top() + ScreenGap, area.top() + area.height() - PopupHeight - ScreenGap));

    if (QGuiApplication::platformName() == QLatin1String("wayland")) {
        auto *layer = LayerShellQt::Window::get(windowHandle());
        layer->setScreen(screen);
        layer->setMargins(QMargins(left - area.left(), top - area.top(), 0, 0));
    } else {
        move(left, top);
    }
}

bool PopupWindow::isTerminal(const QString &windowClass) const
{
    const auto parts = windowClass.toLower().split(QLatin1Char('.'), Qt::SkipEmptyParts);
    return std::any_of(parts.begin(), parts.end(), [this](const QString &part) {
        return m_terminalClasses.contains(part, Qt::CaseInsensitive);
    });
}

void PopupWindow::commit(QMimeData *data)
{
    if (!isVisible()) { // A single click can emit both clicked and activated.
        delete data;
        return;
    }
    // Wayland only honours clipboard changes from the focused client, so this
    // has to happen before hiding. The clipboard takes ownership of data.
    QApplication::clipboard()->setMimeData(data);
    hide();
    const bool terminal = isTerminal(m_activeClass);
    QTimer::singleShot(FocusReturnMs, m_injector, [this, terminal] {
        m_injector->paste(terminal);
    });
}

void PopupWindow::focusCurrentPage()
{
    QWidget *page = m_tabs->currentWidget();
    if (page == m_clipboard) {
        m_clipboard->focusSearch();
    } else if (page == m_emoji) {
        m_emoji->activate();
    } else {
        m_symbols->focusSearch();
    }
}

bool PopupWindow::eventFilter(QObject *watched, QEvent *event)
{
    // Installed on the application so these beat KCharSelect and QML, which
    // would otherwise consume Tab and Escape themselves.
    if (event->type() == QEvent::KeyPress && !QApplication::activePopupWidget()) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            hide();
            return true;
        }
        if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
            const int count = m_tabs->count();
            const int step = key->key() == Qt::Key_Backtab ? count - 1 : 1;
            m_tabs->setCurrentIndex((m_tabs->currentIndex() + step) % count);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PopupWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::ActivationChange || isActiveWindow() || !isVisible()) {
        return;
    }
    // Opening a combo box in KCharSelect briefly deactivates this window, so
    // confirm that nothing of ours has focus before closing.
    QTimer::singleShot(DeactivateGraceMs, this, [this] {
        if (isVisible() && !QApplication::activeWindow() && !QApplication::activePopupWidget()) {
            hide();
        }
    });
}

void PopupWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    qApp->installEventFilter(this);
}

void PopupWindow::hideEvent(QHideEvent *event)
{
    qApp->removeEventFilter(this);
    QWidget::hideEvent(event);
}

void PopupWindow::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(palette().window());
    QColor border = palette().windowText().color();
    border.setAlphaF(0.25);
    painter.setPen(border);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
}
