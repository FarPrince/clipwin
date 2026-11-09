#pragma once

#include <QStringList>
#include <QWidget>

class QMimeData;
class QTabWidget;
class ClipboardPage;
class EmojiPage;
class KlipperStore;
class PasteInjector;
class PinStore;
class SymbolPage;

class PopupWindow : public QWidget
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.clipwin")

public:
    PopupWindow(KlipperStore *store, PinStore *pins, PasteInjector *injector);

    void setCurrentPage(int index);

public Q_SLOTS:
    /// Toggles the popup at global compositor coordinates.
    Q_SCRIPTABLE void Show(int x, int y, const QString &activeWindowClass);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void commit(QMimeData *data);
    void focusCurrentPage();
    void place(int x, int y);
    bool isTerminal(const QString &windowClass) const;

    KlipperStore *m_store;
    PasteInjector *m_injector;
    QTabWidget *m_tabs;
    ClipboardPage *m_clipboard;
    EmojiPage *m_emoji;
    SymbolPage *m_symbols;
    QString m_activeClass;
    QStringList m_terminalClasses;
};
