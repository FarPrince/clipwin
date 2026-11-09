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
    /// Tells the user the entry was copied but focus never came back to paste it.
    void notifyNotPasted();

    /// Whether the current keyboard layout has a V. True if Plasma can't say.
    static bool activeLayoutIsLatin();

private:
    void sendKey(int keysym, bool pressed);
    void notify(const QString &body);

    org_kde_kwin_fake_input *m_input = nullptr;
    bool m_notified = false;
    bool m_physicalV = false;
};
