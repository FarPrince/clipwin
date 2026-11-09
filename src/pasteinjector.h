#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

/// Sends the paste keystroke through the RemoteDesktop portal, which is the
/// supported route for synthetic input on Wayland. KDE asks permission once.
class PasteInjector : public QObject
{
    Q_OBJECT

public:
    explicit PasteInjector(QObject *parent = nullptr);

    void start();
    void paste(bool terminal);

    static void resetPermission();

private Q_SLOTS:
    void onResponse(uint code, const QVariantMap &results);
    void onSessionClosed();

private:
    enum class Stage { Idle, CreateSession, SelectDevices, Start, Ready, Denied };

    void request(Stage stage, const QString &method, const QVariantList &args, QVariantMap options);
    void sendKey(int keysym, bool pressed);
    void notifyCopiedOnly();
    void disconnectResponse();

    Stage m_stage = Stage::Idle;
    QString m_session;
    QString m_requestPath;
    QString m_restoreToken;
    uint m_tokenCounter = 0;
    bool m_notified = false;
};
