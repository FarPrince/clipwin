#include "popupwindow.h"

#include "charactermodel.h"
#include "clipboardmodel.h"
#include "colorscheme.h"
#include "klipperstore.h"
#include "pasteinjector.h"

#include <LayerShellQt/Window>

#include <QApplication>
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QtQml/qqmlextensionplugin.h>

#include <algorithm>

Q_IMPORT_QML_PLUGIN(M3EPlugin)
Q_IMPORT_QML_PLUGIN(ClipWinPlugin)

namespace
{
// The panel is 360x460. The window is a little larger so the opening spring's
// overshoot isn't cut off at the surface edge.
constexpr int WindowWidth = 372;
constexpr int WindowHeight = 472;
constexpr int ScreenGap = 8;
constexpr int FocusReturnMs = 120;
constexpr int FocusGiveUpMs = 600;
constexpr int DeactivateGraceMs = 60;

// Matched against each dot-separated part of the window class, lowercased, so
// "org.kde.konsole" matches "konsole" and "footage-editor" does not match "foot".
const QStringList DefaultTerminalClasses = {
    QStringLiteral("konsole"),
    QStringLiteral("yakuake"),
    QStringLiteral("alacritty"),
    QStringLiteral("kitty"),
    QStringLiteral("foot"),
    QStringLiteral("footclient"),
    QStringLiteral("wezterm"),
    QStringLiteral("wezterm-gui"),
    QStringLiteral("ghostty"),
    QStringLiteral("gnome-terminal"),
    QStringLiteral("gnome-terminal-server"),
    QStringLiteral("terminal"),
    QStringLiteral("console"),
    QStringLiteral("kgx"),
    QStringLiteral("ptyxis"),
    QStringLiteral("xfce4-terminal"),
    QStringLiteral("tilix"),
    QStringLiteral("terminator"),
    QStringLiteral("rio"),
    QStringLiteral("warp"),
    QStringLiteral("tabby"),
    QStringLiteral("contour"),
    QStringLiteral("cool-retro-term"),
};
}

PopupWindow::PopupWindow(KlipperStore *store, PinStore *pins, PasteInjector *injector)
    : m_store(store)
    , m_injector(injector)
    , m_clipboard(new ClipboardModel(store, pins, this))
    , m_symbols(new CharacterModel(this))
    , m_colors(new ColorScheme(this))
    , m_pasteDelay(new QTimer(this))
    , m_pasteGiveUp(new QTimer(this))
{
    m_pasteDelay->setSingleShot(true);
    m_pasteDelay->setInterval(FocusReturnMs);
    connect(m_pasteDelay, &QTimer::timeout, this, &PopupWindow::tryPaste);
    m_pasteGiveUp->setSingleShot(true);
    m_pasteGiveUp->setInterval(FocusGiveUpMs);
    connect(m_pasteGiveUp, &QTimer::timeout, this, &PopupWindow::abandonPaste);

    setFlag(Qt::FramelessWindowHint);
    setColor(Qt::transparent);
    setResizeMode(QQuickView::SizeRootObjectToView);
    setMinimumSize(QSize(WindowWidth, WindowHeight));
    setMaximumSize(QSize(WindowWidth, WindowHeight));
    resize(WindowWidth, WindowHeight);

    QSettings settings(QStringLiteral("clipwin"), QStringLiteral("clipwin"));
    if (!settings.contains(QStringLiteral("terminalClasses"))) {
        settings.setValue(QStringLiteral("terminalClasses"), DefaultTerminalClasses);
    }
    m_terminalClasses = settings.value(QStringLiteral("terminalClasses")).toStringList();

    engine()->addImageProvider(QStringLiteral("clip"), m_clipboard->createImageProvider());
    setInitialProperties({
        {QStringLiteral("clipboard"), QVariant::fromValue(m_clipboard)},
        {QStringLiteral("symbols"), QVariant::fromValue(m_symbols)},
        {QStringLiteral("colors"), QVariant::fromValue(m_colors)},
    });
    loadFromModule("ClipWin", "Main");
    if (status() != QQuickView::Ready) {
        const auto failures = errors();
        for (const QQmlError &error : failures) {
            qWarning("%s", qPrintable(error.toString()));
        }
        qFatal("ClipWin's interface failed to load");
    }

    connect(rootObject(), SIGNAL(textPicked(QString)), this, SLOT(onTextPicked(QString)));
    connect(rootObject(), SIGNAL(closeRequested()), this, SLOT(onCloseRequested()));
    connect(m_clipboard, &ClipboardModel::picked, this, &PopupWindow::commit);
    connect(m_clipboard, &ClipboardModel::handBack, this, [this](QMimeData *data) {
        Q_EMIT handedBack(data->text());
        if (m_injector) {
            // The popup still has focus here, which Wayland requires.
            QApplication::clipboard()->setMimeData(data);
        } else {
            delete data;
        }
    });

    connect(this, &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible) {
            m_clipboard->popupClosed();
        }
    });

    connect(this, &QWindow::activeChanged, this, [this] {
        if (isActive() || !isVisible()) {
            return;
        }
        QTimer::singleShot(DeactivateGraceMs, this, [this] {
            if (isVisible() && !isActive()) {
                hide(); // Nobody is looking, so there's no closing animation.
            }
        });
    });

    if (QGuiApplication::platformName() == QLatin1String("wayland")) {
        create(); // The QWindow the layer-shell role attaches to.
        auto *layer = LayerShellQt::Window::get(this);
        layer->setScope(QStringLiteral("clipwin"));
        layer->setLayer(LayerShellQt::Window::LayerOverlay);
        layer->setAnchors({LayerShellQt::Window::AnchorTop, LayerShellQt::Window::AnchorLeft});
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
        layer->setExclusiveZone(-1); // Margins measured from the full output, ignoring panels.
    }
}

void PopupWindow::Show(int x, int y, const QString &activeWindowClass, const QString &activeWindowId)
{
    if (isVisible()) {
        QMetaObject::invokeMethod(rootObject(), "animateClose");
        return;
    }
    m_pastePending = false;
    m_pasteDelay->stop();
    m_pasteGiveUp->stop();
    m_activeClass = activeWindowClass;
    m_targetWindow = activeWindowId;
    m_focusedWindow = activeWindowId;
    m_clipboard->prepareToOpen();
    QMetaObject::invokeMethod(rootObject(), "prepareToOpen");
    place(x, y);
    show();
    requestActivate();
    QMetaObject::invokeMethod(rootObject(), "animateOpen");
}

void PopupWindow::place(int x, int y)
{
    const QPoint cursor(x, y);
    QScreen *target = QGuiApplication::screenAt(cursor);
    if (!target) {
        target = QGuiApplication::primaryScreen();
    }
    const QRect area = target->geometry();
    const int left = std::clamp(x, area.left() + ScreenGap, std::max(area.left() + ScreenGap, area.left() + area.width() - WindowWidth - ScreenGap));
    const int top = std::clamp(y, area.top() + ScreenGap, std::max(area.top() + ScreenGap, area.top() + area.height() - WindowHeight - ScreenGap));

    if (QGuiApplication::platformName() == QLatin1String("wayland")) {
        auto *layer = LayerShellQt::Window::get(this);
        layer->setScreen(target);
        layer->setMargins(QMargins(left - area.left(), top - area.top(), 0, 0));
    } else {
        setPosition(left, top);
    }
}

bool PopupWindow::isTerminal(const QString &windowClass) const
{
    const auto parts = windowClass.toLower().split(QLatin1Char('.'), Qt::SkipEmptyParts);
    return std::any_of(parts.begin(), parts.end(), [this](const QString &part) {
        return m_terminalClasses.contains(part, Qt::CaseInsensitive);
    });
}

void PopupWindow::onTextPicked(const QString &text)
{
    auto *data = new QMimeData;
    data->setText(text);
    commit(data);
}

void PopupWindow::onCloseRequested()
{
    hide();
}

void PopupWindow::commit(QMimeData *data)
{
    if (!isVisible()) {
        delete data;
        return;
    }
    Q_EMIT committed(data->text());
    if (m_injector) {
        // Wayland only honours clipboard changes from the focused client, so this
        // has to happen before hiding. The clipboard takes ownership of data.
        QApplication::clipboard()->setMimeData(data);
    } else {
        delete data;
    }
    hide(); // At once, because the paste shouldn't wait on an animation.
    m_pastePending = true;
    m_pasteDelay->start();
    m_pasteGiveUp->start();
}

void PopupWindow::WindowActivated(const QString &windowId)
{
    m_focusedWindow = windowId;
    if (!m_pasteDelay->isActive()) {
        tryPaste();
    }
}

void PopupWindow::tryPaste()
{
    // Keystrokes go to whatever has focus, and the entry could be a password.
    if (!m_pastePending || m_targetWindow.isEmpty() || m_focusedWindow != m_targetWindow) {
        return;
    }
    m_pastePending = false;
    m_pasteGiveUp->stop();
    const bool terminal = isTerminal(m_activeClass);
    Q_EMIT pasteDecided(true, terminal);
    if (m_injector) {
        m_injector->paste(terminal);
    }
}

void PopupWindow::abandonPaste()
{
    m_pastePending = false;
    Q_EMIT pasteDecided(false, false);
    if (m_injector) {
        m_injector->notifyNotPasted();
    }
}
