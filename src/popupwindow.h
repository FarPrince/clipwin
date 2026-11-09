#pragma once

#include <QQuickView>
#include <QStringList>

class QMimeData;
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
    Q_SCRIPTABLE void Show(int x, int y, const QString &activeWindowClass);

Q_SIGNALS:
    void committed(const QString &text);
    void handedBack(const QString &text);

private Q_SLOTS:
    void onTextPicked(const QString &text);
    void onCloseRequested();

private:
    void commit(QMimeData *data);
    void place(int x, int y);
    bool isTerminal(const QString &windowClass) const;

    KlipperStore *m_store;
    PasteInjector *m_injector;
    ClipboardModel *m_clipboard;
    CharacterModel *m_symbols;
    ColorScheme *m_colors;
    QString m_activeClass;
    QStringList m_terminalClasses;
};
