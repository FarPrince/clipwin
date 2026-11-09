#include "pasteinjector.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

#include <QDebug>

namespace
{
const QString Portal = QStringLiteral("org.freedesktop.portal.Desktop");
const QString PortalPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString RemoteDesktop = QStringLiteral("org.freedesktop.portal.RemoteDesktop");
const QString RequestInterface = QStringLiteral("org.freedesktop.portal.Request");
const QString SessionInterface = QStringLiteral("org.freedesktop.portal.Session");

constexpr uint DeviceKeyboard = 1;
constexpr uint PersistUntilRevoked = 2;
constexpr uint ResponseCancelled = 1;

// Keysyms rather than keycodes, so V is V on non-QWERTY layouts.
constexpr int KeyControl = 0xffe3;
constexpr int KeyShift = 0xffe1;
constexpr int KeyV = 0x76;

constexpr int KeyGapMs = 15;
constexpr int KeyHoldMs = 40;
constexpr int SafetyReleaseMs = 100;

QString stateDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/clipwin");
}

QString tokenFile()
{
    return stateDir() + QStringLiteral("/restore-token");
}

QString deniedFile()
{
    return stateDir() + QStringLiteral("/denied");
}

void writeState(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(stateDir());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(bytes);
        if (file.commit()) {
            QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
        }
    }
}
}

PasteInjector::PasteInjector(QObject *parent)
    : QObject(parent)
{
}

void PasteInjector::resetPermission()
{
    QFile::remove(tokenFile());
    QFile::remove(deniedFile());
}

void PasteInjector::start()
{
    if (QFile::exists(deniedFile())) {
        m_stage = Stage::Denied; // Don't nag at every login; see --reset-paste-permission.
        return;
    }
    QFile token(tokenFile());
    if (token.open(QIODevice::ReadOnly)) {
        m_restoreToken = QString::fromUtf8(token.readAll()).trimmed();
    }

    QVariantMap options;
    options.insert(QStringLiteral("session_handle_token"), QStringLiteral("clipwin%1").arg(++m_tokenCounter));
    request(Stage::CreateSession, QStringLiteral("CreateSession"), {}, options);
}

void PasteInjector::request(Stage stage, const QString &method, const QVariantList &args, QVariantMap options)
{
    auto bus = QDBusConnection::sessionBus();
    const QString handle = QStringLiteral("clipwinreq%1").arg(++m_tokenCounter);
    options.insert(QStringLiteral("handle_token"), handle);

    // The Response signal can fire as soon as the call lands, so subscribe to
    // the path the portal will use before making the call.
    QString sender = bus.baseService().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    disconnectResponse();
    m_requestPath = PortalPath + QStringLiteral("/request/") + sender + QLatin1Char('/') + handle;
    bus.connect(Portal, m_requestPath, RequestInterface, QStringLiteral("Response"), this, SLOT(onResponse(uint, QVariantMap)));

    QDBusMessage call = QDBusMessage::createMethodCall(Portal, PortalPath, RemoteDesktop, method);
    call.setArguments(QVariantList(args) << options);
    m_stage = stage;
    bus.asyncCall(call);
}

void PasteInjector::disconnectResponse()
{
    if (!m_requestPath.isEmpty()) {
        QDBusConnection::sessionBus().disconnect(Portal, m_requestPath, RequestInterface, QStringLiteral("Response"), this, SLOT(onResponse(uint, QVariantMap)));
        m_requestPath.clear();
    }
}

void PasteInjector::onResponse(uint code, const QVariantMap &results)
{
    if (code != 0) {
        qWarning() << "Portal refused paste permission at stage" << int(m_stage) << "code" << code;
        const bool cancelledDialog = m_stage == Stage::Start && code == ResponseCancelled;
        m_stage = Stage::Denied;
        if (cancelledDialog) {
            writeState(deniedFile(), {});
        }
        return;
    }

    switch (m_stage) {
    case Stage::CreateSession: {
        m_session = results.value(QStringLiteral("session_handle")).toString();
        QDBusConnection::sessionBus().connect(Portal, m_session, SessionInterface, QStringLiteral("Closed"), this, SLOT(onSessionClosed()));
        QVariantMap options;
        options.insert(QStringLiteral("types"), DeviceKeyboard);
        options.insert(QStringLiteral("persist_mode"), PersistUntilRevoked);
        if (!m_restoreToken.isEmpty()) {
            options.insert(QStringLiteral("restore_token"), m_restoreToken);
        }
        request(Stage::SelectDevices, QStringLiteral("SelectDevices"), {QVariant::fromValue(QDBusObjectPath(m_session))}, options);
        break;
    }
    case Stage::SelectDevices:
        request(Stage::Start, QStringLiteral("Start"), {QVariant::fromValue(QDBusObjectPath(m_session)), QString()}, {});
        break;
    case Stage::Start: {
        disconnectResponse();
        const QString token = results.value(QStringLiteral("restore_token")).toString();
        if (!token.isEmpty()) { // Tokens are single-use; each session issues the next.
            m_restoreToken = token;
            writeState(tokenFile(), token.toUtf8());
        }
        const uint devices = results.value(QStringLiteral("devices")).toUInt();
        m_stage = (devices & DeviceKeyboard) ? Stage::Ready : Stage::Denied;
        break;
    }
    default:
        break;
    }
}

void PasteInjector::onSessionClosed()
{
    m_session.clear();
    if (m_stage != Stage::Denied) {
        m_stage = Stage::Idle;
        start();
    }
}

void PasteInjector::sendKey(int keysym, bool pressed)
{
    QDBusMessage call = QDBusMessage::createMethodCall(Portal, PortalPath, RemoteDesktop, QStringLiteral("NotifyKeyboardKeysym"));
    call << QVariant::fromValue(QDBusObjectPath(m_session)) << QVariantMap() << keysym << uint(pressed ? 1 : 0);
    QDBusConnection::sessionBus().asyncCall(call);
}

void PasteInjector::paste(bool terminal)
{
    if (m_stage != Stage::Ready) {
        notifyCopiedOnly();
        return;
    }
    // Typed like a person would: fired with no gaps, V could stick down and
    // auto-repeat. The trailing releases are a safety net against that, and
    // are harmless because KWin ignores a release for a key that isn't down.
    int at = 0;
    const auto send = [&](int gap, int keysym, bool pressed) {
        at += gap;
        QTimer::singleShot(at, this, [this, keysym, pressed] {
            if (m_stage == Stage::Ready) {
                sendKey(keysym, pressed);
            }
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

void PasteInjector::notifyCopiedOnly()
{
    if (m_notified) {
        return;
    }
    m_notified = true;
    QDBusInterface notifications(QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"), QStringLiteral("org.freedesktop.Notifications"));
    notifications.call(QDBus::NoBlock, QStringLiteral("Notify"), QStringLiteral("ClipWin"), uint(0), QStringLiteral("klipper"),
                       tr("Copied"), tr("Automatic paste isn't allowed, so press Ctrl+V to paste. Run clipwin --reset-paste-permission to be asked again."),
                       QStringList(), QVariantMap(), 6000);
}
