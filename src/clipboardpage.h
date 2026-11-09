#pragma once

#include "klipperstore.h"

#include <QHash>
#include <QPixmap>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMimeData;
class QTimer;
class PinStore;

class ClipboardPage : public QWidget
{
    Q_OBJECT

public:
    ClipboardPage(KlipperStore *store, PinStore *pins, QWidget *parent = nullptr);

    void reset();
    void focusSearch();

Q_SIGNALS:
    void picked(QMimeData *data);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Entry {
        ClipItem item;
        ClipFormats pinnedFormats;
        bool pinned = false;
    };

    void refresh(bool force = false);
    void retryThumbnails();
    void applyFilter();
    void moveCurrent(int direction);
    void pick(int row);
    void togglePin(const Entry &entry);
    void removeEntry(const Entry &entry);
    void clearAll();
    QWidget *createCard(const Entry &entry);
    QPixmap thumbnail(const Entry &entry);

    KlipperStore *m_store;
    PinStore *m_pins;
    QLineEdit *m_search;
    QListWidget *m_list;
    QLabel *m_empty;
    QTimer *m_thumbnailRetry;
    QList<Entry> m_entries;
    QHash<QString, QPixmap> m_thumbnails;
    QString m_signature;
    bool m_missingThumbnail = false;
    int m_thumbnailRetries = 0;
};
