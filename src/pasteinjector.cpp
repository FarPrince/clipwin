#include "pasteinjector.h"

#include "fake-input-client-protocol.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QTimer>
#include <QtGui/qguiapplication_platform.h>

#include <cstring>

#include <wayland-client.h>

namespace
{
constexpr uint32_t KeysymVersion = 6; // First version with keyboard_keysym.

// Keysyms rather than keycodes, so V is V on Dvorak and other remapped layouts.
constexpr int KeyControl = 0xffe3;
constexpr int KeyShift = 0xffe1;
constexpr int KeyV = 0x76;
constexpr uint32_t EvdevKeyV = 47;

constexpr int KeyGapMs = 15;
constexpr int KeyHoldMs = 40;
constexpr int SafetyReleaseMs = 100;
constexpr int LayoutQueryMs = 200;

// KWin only looks for a keysym in the active layout, so these have no V to find.
const QStringList NonLatinLayouts = {
    QStringLiteral("af"), QStringLiteral("am"), QStringLiteral("ara"), QStringLiteral("bd"), QStringLiteral("bg"), QStringLiteral("bt"), QStringLiteral("by"),
    QStringLiteral("et"), QStringLiteral("ge"), QStringLiteral("gr"),  QStringLiteral("il"), QStringLiteral("in"), QStringLiteral("iq"), QStringLiteral("ir"),
    QStringLiteral("kg"), QStringLiteral("kh"), QStringLiteral("kz"),  QStringLiteral("la"), QStringLiteral("lk"), QStringLiteral("mk"), QStringLiteral("mm"),
    QStringLiteral("mn"), QStringLiteral("mv"), QStringLiteral("np"),  QStringLiteral("pk"), QStringLiteral("rs"), QStringLiteral("ru"), QStringLiteral("sy"),
    QStringLiteral("th"), QStringLiteral("tj"), QStringLiteral("ua"),  QStringLiteral("uz"),
};

void onGlobal(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    if (version >= KeysymVersion && std::strcmp(interface, org_kde_kwin_fake_input_interface.name) == 0) {
        *static_cast<org_kde_kwin_fake_input **>(data) =
            static_cast<org_kde_kwin_fake_input *>(wl_registry_bind(registry, name, &org_kde_kwin_fake_input_interface, KeysymVersion));
    }
}

void onGlobalRemove(void *, wl_registry *, uint32_t)
{
}

const wl_registry_listener RegistryListener = {onGlobal, onGlobalRemove};
}

PasteInjector::PasteInjector(QObject *parent)
    : QObject(parent)
{
}

PasteInjector::~PasteInjector()
{
    if (m_input) {
        org_kde_kwin_fake_input_destroy(m_input);
    }
}

bool PasteInjector::start()
{
    const auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    wl_display *display = wayland ? wayland->display() : nullptr;
    if (!display) {
        return false;
    }

    // A private queue, so waiting for the reply can't dispatch Qt's events here.
    wl_event_queue *queue = wl_display_create_queue(display);
    auto *wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapper), queue);
    wl_registry *registry = wl_display_get_registry(wrapper);
    wl_registry_add_listener(registry, &RegistryListener, &m_input);
    wl_display_roundtrip_queue(display, queue);
    wl_registry_destroy(registry);
    wl_proxy_wrapper_destroy(wrapper);

    if (m_input) {
        wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(m_input), nullptr);
        org_kde_kwin_fake_input_authenticate(m_input, "ClipWin", "Paste the entry picked from the clipboard popup");
        wl_display_flush(display);
    }
    wl_event_queue_destroy(queue);
    return m_input;
}

bool PasteInjector::activeLayoutIsLatin()
{
    const auto ask = [](const QString &method) {
        const auto message =
            QDBusMessage::createMethodCall(QStringLiteral("org.kde.keyboard"), QStringLiteral("/Layouts"), QStringLiteral("org.kde.KeyboardLayouts"), method);
        return QDBusConnection::sessionBus().call(message, QDBus::Block, LayoutQueryMs);
    };
    const QDBusMessage current = ask(QStringLiteral("getLayout"));
    const QDBusMessage list = ask(QStringLiteral("getLayoutsList"));
    if (current.type() != QDBusMessage::ReplyMessage || list.type() != QDBusMessage::ReplyMessage) {
        return true;
    }

    const uint active = current.arguments().constFirst().toUInt();
    const QDBusArgument layouts = list.arguments().constFirst().value<QDBusArgument>();
    bool latin = true;
    layouts.beginArray();
    for (uint index = 0; !layouts.atEnd(); ++index) {
        QString shortName, displayName, longName;
        layouts.beginStructure();
        layouts >> shortName >> displayName >> longName;
        layouts.endStructure();
        if (index == active) {
            latin = !NonLatinLayouts.contains(shortName);
        }
    }
    layouts.endArray();
    return latin;
}

void PasteInjector::sendKey(int keysym, bool pressed)
{
    if (keysym == KeyV && m_physicalV) {
        org_kde_kwin_fake_input_keyboard_key(m_input, EvdevKeyV, pressed ? 1 : 0);
    } else {
        org_kde_kwin_fake_input_keyboard_keysym(m_input, keysym, pressed ? 1 : 0);
    }
    wl_display_flush(qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()->display());
}

void PasteInjector::paste(bool terminal)
{
    if (!m_input) {
        if (!m_notified) {
            m_notified = true;
            notify(tr("KWin didn't allow automatic paste, so press Ctrl+V to paste."));
        }
        return;
    }
    // Without a V in the layout, the key in V's place is what a person would press.
    m_physicalV = !activeLayoutIsLatin();
    // Typed like a person would: fired with no gaps, V could stick down and
    // auto-repeat. The trailing releases are a safety net against that, and
    // are harmless because KWin ignores a release for a key that isn't down.
    int at = 0;
    const auto send = [&](int gap, int keysym, bool pressed) {
        at += gap;
        QTimer::singleShot(at, this, [this, keysym, pressed] {
            sendKey(keysym, pressed);
        });
    };
    send(0, KeyControl, true);
    if (terminal) {
        send(KeyGapMs, KeyShift, true);
    }
    send(KeyGapMs, KeyV, true);
    send(KeyHoldMs, KeyV, false);
    if (terminal) {
        send(KeyGapMs, KeyShift, false);
    }
    send(KeyGapMs, KeyControl, false);

    send(SafetyReleaseMs, KeyV, false);
    if (terminal) {
        send(0, KeyShift, false);
    }
    send(0, KeyControl, false);
}

void PasteInjector::notifyNotPasted()
{
    notify(tr("Focus didn't return to your window, so it wasn't pasted. Press Ctrl+V to paste."));
}

void PasteInjector::notify(const QString &body)
{
    QDBusInterface notifications(QStringLiteral("org.freedesktop.Notifications"),
                                 QStringLiteral("/org/freedesktop/Notifications"),
                                 QStringLiteral("org.freedesktop.Notifications"));
    notifications.call(QDBus::NoBlock,
                       QStringLiteral("Notify"),
                       QStringLiteral("ClipWin"),
                       uint(0),
                       QStringLiteral("klipper"),
                       tr("Copied"),
                       body,
                       QStringList(),
                       QVariantMap(),
                       6000);
}
