#include "clipboardmodel.h"

#include "pinstore.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QMimeData>
#include <QMutex>
#include <QMutexLocker>
#include <QQuickImageProvider>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <iterator>
#include <utility>

namespace
{
constexpr int MaxImageWidth = 228; // The text column of an entry.
constexpr int MaxImageHeight = 100;
constexpr int ImageRetryMs = 400;
constexpr int ImageMaxRetries = 8;
constexpr int PreviewSourceChars = 2000;

QMimeData *toMimeData(const ClipFormats &formats, const QString &text)
{
    auto *data = new QMimeData;
    for (auto it = formats.begin(); it != formats.end(); ++it) {
        data->setData(it.key(), it.value());
    }
    if (!data->hasText() && !text.isEmpty()) {
        data->setText(text);
    }
    return data;
}

/// A format that sorts first isn't necessarily one Qt has a decoder for.
QByteArray decodableImage(const ClipFormats &formats)
{
    for (auto it = formats.begin(); it != formats.end(); ++it) {
        if (!it.key().startsWith(QLatin1String("image/"))) {
            continue;
        }
        QByteArray bytes = it.value();
        QBuffer buffer(&bytes);
        QImageReader reader(&buffer);
        reader.setDecideFormatFromContent(true);
        if (reader.canRead()) {
            return bytes;
        }
    }
    return {};
}

QSize fittedSize(const QSize &natural)
{
    const QSize bounds(MaxImageWidth, MaxImageHeight);
    if (natural.width() <= bounds.width() && natural.height() <= bounds.height()) {
        return natural;
    }
    return natural.scaled(bounds, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
}

QString providerId(const QString &entryId)
{
    return QString::fromLatin1(entryId.toUtf8().toHex());
}
}

/// Decodes on Qt Quick's loader thread, at the size the entry shows.
class ClipImageProvider : public QQuickImageProvider
{
public:
    ClipImageProvider()
        : QQuickImageProvider(QQuickImageProvider::Image, QQuickImageProvider::ForceAsynchronousImageLoading)
    {
    }

    struct Source {
        QString path;
        QByteArray bytes;
    };

    void setSources(const QHash<QString, Source> &sources)
    {
        const QMutexLocker lock(&m_mutex);
        m_sources = sources;
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        Source source;
        {
            const QMutexLocker lock(&m_mutex);
            source = m_sources.value(id);
        }
        QBuffer buffer(&source.bytes);
        QImageReader reader;
        if (source.path.isEmpty()) {
            reader.setDevice(&buffer);
        } else {
            reader.setFileName(source.path);
        }
        reader.setDecideFormatFromContent(true);
        reader.setAutoTransform(true);
        const QSize natural = reader.size();
        if (natural.isValid() && requestedSize.isValid() && (natural.width() > requestedSize.width() || natural.height() > requestedSize.height())) {
            reader.setScaledSize(natural.scaled(requestedSize, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
        }
        const QImage image = reader.read();
        if (size) {
            *size = image.size();
        }
        return image;
    }

private:
    QMutex m_mutex;
    QHash<QString, Source> m_sources;
};

ClipboardModel::ClipboardModel(KlipperStore *store, PinStore *pins, QObject *parent)
    : QAbstractListModel(parent)
    , m_store(store)
    , m_pins(pins)
    , m_imageRetry(new QTimer(this))
{
    m_imageRetry->setSingleShot(true);
    m_imageRetry->setInterval(ImageRetryMs);
    connect(m_imageRetry, &QTimer::timeout, this, &ClipboardModel::retryImages);
    connect(m_store, &KlipperStore::changed, this, &ClipboardModel::rebuild);
}

QQuickImageProvider *ClipboardModel::createImageProvider()
{
    m_provider = new ClipImageProvider;
    rebuild();
    return m_provider;
}

int ClipboardModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_visible.size());
}

QVariant ClipboardModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_visible.size()) {
        return {};
    }
    const Entry &entry = m_visible.at(index.row());
    switch (role) {
    case PreviewRole:
        return entry.preview;
    case ImageUrlRole:
        return entry.imageUrl;
    case ImageWidthRole:
        return entry.imageSize.width();
    case ImageHeightRole:
        return entry.imageSize.height();
    case PinnedRole:
        return entry.pinned;
    default:
        return {};
    }
}

QHash<int, QByteArray> ClipboardModel::roleNames() const
{
    return {
        {PreviewRole, "preview"},
        {ImageUrlRole, "imageUrl"},
        {ImageWidthRole, "imageWidth"},
        {ImageHeightRole, "imageHeight"},
        {PinnedRole, "pinned"},
    };
}

QString ClipboardModel::filter() const
{
    return m_filter;
}

void ClipboardModel::setFilter(const QString &filter)
{
    if (filter == m_filter) {
        return;
    }
    m_filter = filter;
    m_resetOnNextUpdate = true; // New results replace the old at once, without row animations.
    showEntries(matching(m_entries));
    Q_EMIT filterChanged();
}

void ClipboardModel::prepareToOpen()
{
    if (!m_filter.isEmpty()) {
        m_filter.clear();
        Q_EMIT filterChanged();
    }
    m_imageRetries = 0;
    m_resetOnNextUpdate = true;
    m_store->reload(); // Its changed signal runs rebuild().
}

void ClipboardModel::measureImage(Entry &entry, const QHash<QString, QSize> &known)
{
    const bool ownCopy = entry.pinned || entry.kept;
    if (ownCopy) {
        entry.imageBytes = decodableImage(entry.pinnedFormats);
        if (entry.imageBytes.isEmpty()) {
            return;
        }
    }
    const QString key = (ownCopy ? QStringLiteral("own:") : QStringLiteral("klipper:")) + entry.item.id;
    QSize natural = known.value(key);
    if (!natural.isValid()) {
        QBuffer buffer(&entry.imageBytes);
        QImageReader reader;
        if (ownCopy) {
            reader.setDevice(&buffer);
        } else if (!entry.item.imagePath.isEmpty()) {
            reader.setFileName(entry.item.imagePath);
        }
        reader.setDecideFormatFromContent(true);
        reader.setAutoTransform(true);
        if (!reader.device() || !reader.canRead()) {
            // Klipper can add the row before its image is attached or its file is
            // written, which shows up as an unreadable file or a blank entry.
            if (!ownCopy && (!entry.item.imagePath.isEmpty() || entry.item.text.trimmed().isEmpty())) {
                m_missingImage = true;
            }
            return;
        }
        natural = reader.size();
    }
    m_imageSizes.insert(key, natural);
    entry.imageSize = fittedSize(natural);
    entry.imageUrl = QStringLiteral("image://clip/") + providerId(entry.item.id);
}

QList<ClipboardModel::Entry> ClipboardModel::matching(const QList<Entry> &entries) const
{
    const QString needle = m_filter.trimmed();
    if (needle.isEmpty()) {
        return entries;
    }
    QList<Entry> result;
    std::copy_if(entries.begin(), entries.end(), std::back_inserter(result), [&](const Entry &entry) {
        return entry.item.text.contains(needle, Qt::CaseInsensitive);
    });
    return result;
}

void ClipboardModel::rebuild()
{
    QList<Entry> entries;
    m_missingImage = false;
    const QHash<QString, QSize> knownSizes = std::exchange(m_imageSizes, {});

    const auto addEntry = [&](Entry entry) {
        measureImage(entry, knownSizes);
        if (entry.imageUrl.isEmpty()) {
            QString text = entry.item.text.trimmed().left(PreviewSourceChars);
            text.replace(QLatin1Char('\t'), QStringLiteral("    "));
            entry.preview = text.isEmpty() ? tr("(no preview)") : text;
        }
        entries.append(entry);
    };
    const auto pins = m_pins->pins();
    for (const Pin &pin : pins) {
        Entry entry;
        entry.item.id = pin.id;
        entry.item.text = pin.text;
        entry.pinnedFormats = pin.formats;
        entry.pinned = true;
        addEntry(entry);
    }
    const auto items = m_store->items();
    for (const ClipItem &item : items) {
        if (!m_pins->isPinned(item.id) && !m_pins->isHidden(item.id, item.lastUsed)) {
            Entry entry;
            entry.item = item;
            addEntry(entry);
        }
    }
    // At the end, because anything still in Klipper is newer than these.
    const auto kept = m_pins->kept();
    for (const Pin &pin : kept) {
        if (isInHistory(pin, items)) {
            m_pins->forgetKept(pin.id);
            continue;
        }
        Entry entry;
        entry.item.id = pin.id;
        entry.item.text = pin.text;
        entry.pinnedFormats = pin.formats;
        entry.kept = true;
        addEntry(entry);
    }

    if (m_provider) {
        QHash<QString, ClipImageProvider::Source> sources;
        for (const Entry &entry : std::as_const(entries)) {
            if (!entry.imageUrl.isEmpty()) {
                sources.insert(providerId(entry.item.id), {entry.pinned || entry.kept ? QString() : entry.item.imagePath, entry.imageBytes});
            }
        }
        m_provider->setSources(sources);
    }

    m_entries = entries;
    showEntries(matching(m_entries));

    if (!m_missingImage) {
        m_imageRetries = 0;
    } else if (m_imageRetries < ImageMaxRetries && !m_imageRetry->isActive()) {
        ++m_imageRetries;
        m_imageRetry->start();
    }
}

void ClipboardModel::showEntries(const QList<Entry> &target)
{
    if (std::exchange(m_resetOnNextUpdate, false)) {
        beginResetModel();
        m_visible = target;
        endResetModel();
        return;
    }

    // Row-by-row changes keep the scroll position and selection, and are what
    // lets the view animate entries in, out and to their new places.
    QSet<QString> wanted;
    wanted.reserve(target.size());
    for (const Entry &entry : target) {
        wanted.insert(entry.item.id);
    }
    for (int last = int(m_visible.size()) - 1; last >= 0;) {
        if (wanted.contains(m_visible.at(last).item.id)) {
            --last;
            continue;
        }
        int first = last;
        while (first > 0 && !wanted.contains(m_visible.at(first - 1).item.id)) {
            --first;
        }
        beginRemoveRows({}, first, last);
        m_visible.remove(first, last - first + 1);
        endRemoveRows();
        last = first - 1;
    }

    for (int row = 0; row < target.size(); ++row) {
        const Entry &after = target.at(row);
        int from = row;
        while (from < m_visible.size() && m_visible.at(from).item.id != after.item.id) {
            ++from;
        }
        if (from == m_visible.size()) {
            beginInsertRows({}, row, row);
            m_visible.insert(row, after);
            endInsertRows();
            continue;
        }
        if (from != row) {
            beginMoveRows({}, from, from, {}, row);
            m_visible.move(from, row);
            endMoveRows();
        }
        const Entry &before = m_visible.at(row);
        const bool changed =
            before.preview != after.preview || before.imageUrl != after.imageUrl || before.imageSize != after.imageSize || before.pinned != after.pinned;
        m_visible[row] = after;
        if (changed) {
            Q_EMIT dataChanged(index(row), index(row));
        }
    }

    // Only reachable if an id was listed twice and now isn't.
    if (m_visible.size() > target.size()) {
        beginRemoveRows({}, int(target.size()), int(m_visible.size()) - 1);
        m_visible.resize(target.size());
        endRemoveRows();
    }
}

bool ClipboardModel::isInHistory(const Pin &pin, const QList<ClipItem> &items)
{
    // Klipper may give a handed-back entry a new id, so the content decides.
    const QString text = pin.text.trimmed();
    QSet<QString> imageHashes;
    for (auto it = pin.formats.begin(); it != pin.formats.end(); ++it) {
        if (it.key().startsWith(QLatin1String("image/"))) {
            imageHashes.insert(QString::fromLatin1(QCryptographicHash::hash(it.value(), QCryptographicHash::Sha1).toHex()));
        }
    }
    return std::any_of(items.begin(), items.end(), [&](const ClipItem &item) {
        // Klipper names each stored format after the SHA-1 of its bytes.
        return item.id == pin.id || (!text.isEmpty() && item.text.trimmed() == text)
            || (!item.imagePath.isEmpty() && imageHashes.contains(QFileInfo(item.imagePath).fileName()));
    });
}

void ClipboardModel::retryImages()
{
    m_store->reload(); // Its changed signal runs rebuild().
}

void ClipboardModel::pick(int row)
{
    if (row < 0 || row >= m_visible.size()) {
        return;
    }
    const Entry &entry = m_visible.at(row);
    Q_EMIT picked(toMimeData(entry.pinned || entry.kept ? entry.pinnedFormats : m_store->formats(entry.item), entry.item.text));
}

void ClipboardModel::togglePin(int row)
{
    if (row < 0 || row >= m_visible.size()) {
        return;
    }
    const Entry entry = m_visible.at(row);
    if (entry.pinned) {
        m_store->reload(); // Clear all may have only just happened.
        const bool inHistory = isInHistory(Pin{entry.item.id, entry.item.text, entry.pinnedFormats}, m_store->items());
        m_pins->unpin(entry.item.id, !inHistory);
        if (!inHistory) {
            Q_EMIT handBack(toMimeData(entry.pinnedFormats, entry.item.text));
        }
    } else {
        m_pins->pin(entry.item.id, entry.item.text, entry.kept ? entry.pinnedFormats : m_store->formats(entry.item));
    }
    rebuild();
}

void ClipboardModel::hideEntry(int row)
{
    if (row < 0 || row >= m_visible.size()) {
        return;
    }
    const Entry entry = m_visible.at(row);
    if (entry.kept) {
        m_pins->forgetKept(entry.item.id);
    } else {
        m_pins->hide(entry.item.id, entry.item.lastUsed);
    }
    rebuild();
}

void ClipboardModel::clearAll()
{
    m_store->clearHistory();
    m_pins->clearHidden();
    m_pins->clearKept();
    rebuild(); // Klipper won't signal a change if its history was already empty.
}
