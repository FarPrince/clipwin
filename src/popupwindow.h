#pragma once

#include <QQuickView>
#include <QStringList>

class QMimeData;
class QTimer;
class CharacterModel;
class ClipboardModel;
class ColorScheme;
class KlipperStore;
class PasteInjector;
class PinStore;

class PopupWindow : public QQuickView
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.clipwin")

public:
    /// With no injector nothing reaches the clipboard: picks and hand-backs only emit their signals.
    PopupWindow(KlipperStore *store, PinStore *pins, PasteInjector *injector);

public Q_SLOTS:
    /// Toggles the popup at global compositor coordinates.
    Q_SCRIPTABLE void Show(int x, int y, const QString &activeWindowClass, const QString &activeWindowId);
    /// KWin's report of a focus change, so a paste only goes to the window it was meant for.
    Q_SCRIPTABLE void WindowActivated(const QString &windowId);

Q_SIGNALS:
    void committed(const QString &text);
    void handedBack(const QString &text);
    void pasteDecided(bool pasted, bool terminal);

private Q_SLOTS:
    void onTextPicked(const QString &text);
    void onCloseRequested();

private:
    void commit(QMimeData *data);
    void putOnClipboard(QMimeData *data);
    void tryPaste();
    void abandonPaste();
    void place(int x, int y);
    bool isTerminal(const QString &windowClass) const;

    PasteInjector *m_injector;
    ClipboardModel *m_clipboard;
    CharacterModel *m_symbols;
    ColorScheme *m_colors;
    QTimer *m_pasteDelay;
    QTimer *m_pasteGiveUp;
    QString m_activeClass;
    QString m_targetWindow;
    QString m_focusedWindow;
    QStringList m_terminalClasses;
    bool m_pastePending = false;
};
