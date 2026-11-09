#pragma once

#include <QObject>

struct org_kde_kwin_fake_input;

/// Sends the paste keystroke through KWin's fake-input interface. KWin only
/// offers it to programs whose desktop file asks for it, and unlike the
/// RemoteDesktop portal it keeps no "Remote Control" indicator in the tray.
class PasteInjector : public QObject
{
    Q_OBJECT

public:
    explicit PasteInjector(QObject *parent = nullptr);
    ~PasteInjector() override;

    /// Returns whether KWin granted the interface.
    bool start();
    void paste(bool terminal);

private:
    void sendKey(int keysym, bool pressed);
    void notifyCopiedOnly();

    org_kde_kwin_fake_input *m_input = nullptr;
    bool m_notified = false;
};
