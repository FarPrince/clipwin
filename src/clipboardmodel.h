#pragma once

#include "klipperstore.h"

#include <QAbstractListModel>
#include <QHash>
#include <QSize>

class QMimeData;
class QQuickImageProvider;
class QTimer;
class ClipImageProvider;
class PinStore;
struct Pin;

/// Pinned items followed by Klipper's history, filtered by the search text.
class ClipboardModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)

public:
    enum Role {
        PreviewRole = Qt::UserRole + 1,
        ImageUrlRole,
        ImageWidthRole,
        ImageHeightRole,
        PinnedRole,
    };

    ClipboardModel(KlipperStore *store, PinStore *pins, QObject *parent = nullptr);

    /// The QML engine takes ownership of the result.
    QQuickImageProvider *createImageProvider();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filter() const;
    void setFilter(const QString &filter);

    /// Called each time the popup opens.
    void prepareToOpen();
    /// Stops refreshing a list nobody can see. The next open reloads it.
    void popupClosed();

    Q_INVOKABLE void pick(int row);
    Q_INVOKABLE void togglePin(int row);
    Q_INVOKABLE void hideEntry(int row);
    Q_INVOKABLE void clearAll();

Q_SIGNALS:
    void picked(QMimeData *data);
    /// An entry Klipper had dropped should go back on the clipboard, which is
    /// the only way to add to Klipper's history with all of an entry's formats.
    void handBack(QMimeData *data);
    void filterChanged();

private:
    struct Entry {
        ClipItem item;
        ClipFormats pinnedFormats;
        QByteArray imageBytes; // The decodable image in pinnedFormats, if any.
        bool pinned = false;
        bool kept = false;
        QString preview;
        QString imageUrl;
        QSize imageSize;
    };

    struct MeasuredImage {
        QSize natural;
        QByteArray bytes; // For an entry with its own copy: the format that can be decoded.
    };

    bool validRow(int row) const
    {
        return row >= 0 && row < m_visible.size();
    }
    void rebuild();
    void retryImages();
    void measureImage(Entry &entry, const QHash<QString, MeasuredImage> &known);
    void showEntries(const QList<Entry> &target);
    QList<Entry> matching(const QList<Entry> &entries) const;
    static bool isInHistory(const Pin &pin, const QList<ClipItem> &items);

    KlipperStore *m_store;
    PinStore *m_pins;
    ClipImageProvider *m_provider = nullptr;
    QTimer *m_imageRetry;
    QList<Entry> m_entries;
    QList<Entry> m_visible; // What the view shows: m_entries that match the filter.
    QHash<QString, MeasuredImage> m_images; // Content-addressed, so an entry never goes stale.
    QString m_filter;
    bool m_resetOnNextUpdate = true; // Nothing animates while the popup is closed.
    bool m_missingImage = false;
    int m_imageRetries = 0;
};
