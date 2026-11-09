#include "clipboardpage.h"

#include "entrydelegate.h"
#include "pinstore.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QTextLayout>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
constexpr int PreviewWidth = 245;
constexpr int CardPaddingX = 10;
constexpr int CardPaddingY = 6; // 5 visible, plus the 1px gap between boxes.
constexpr int ThumbnailRetryMs = 400;
constexpr int ThumbnailMaxRetries = 8;
constexpr int CardButtonSize = 24;
constexpr int CardIconSize = 16;
constexpr int PreviewLines = 3;
constexpr int ThumbnailHeight = 100;
constexpr int PreviewSourceChars = 2000;

// QLabel can't break long unspaced strings without forcing the card wider, so
// the wrapping is done here and the label gets finished lines.
QString previewText(const QString &raw, const QFont &font)
{
    QString text = raw.trimmed().left(PreviewSourceChars);
    text.replace(QLatin1Char('\t'), QStringLiteral("    "));
    text.replace(QLatin1Char('\n'), QChar::LineSeparator);

    QTextLayout layout(text, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);

    QStringList lines;
    int end = 0;
    layout.beginLayout();
    while (lines.size() < PreviewLines) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(PreviewWidth);
        lines << text.mid(line.textStart(), line.textLength()).remove(QChar::LineSeparator);
        end = line.textStart() + line.textLength();
    }
    layout.endLayout();

    if (end < text.size() && !lines.isEmpty()) {
        // A line cut at a newline has nothing of its own left to elide, so it
        // gets an explicit ellipsis instead of borrowing text from the next line.
        const QChar ellipsis(0x2026);
        const QFontMetrics metrics(font);
        const QString tail = text.at(end - 1) == QChar::LineSeparator ? QString() : text.mid(end, 40).section(QChar::LineSeparator, 0, 0);
        QString last = metrics.elidedText(lines.last() + tail, Qt::ElideRight, PreviewWidth - metrics.horizontalAdvance(ellipsis));
        if (!last.endsWith(ellipsis)) {
            last += ellipsis;
        }
        lines.last() = last;
    }
    return lines.join(QLatin1Char('\n'));
}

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

QToolButton *cardButton(const char *iconName, const QString &tooltip, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setIcon(QIcon::fromTheme(QString::fromLatin1(iconName)));
    button->setToolTip(tooltip);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setFixedSize(CardButtonSize, CardButtonSize);
    button->setIconSize(QSize(CardIconSize, CardIconSize));
    return button;
}
}

ClipboardPage::ClipboardPage(KlipperStore *store, PinStore *pins, QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_pins(pins)
    , m_search(new QLineEdit(this))
    , m_list(new QListWidget(this))
    , m_empty(new QLabel(tr("Nothing here yet.\nCopied items will show up in this list."), this))
    , m_thumbnailRetry(new QTimer(this))
{
    m_thumbnailRetry->setSingleShot(true);
    m_thumbnailRetry->setInterval(ThumbnailRetryMs);
    connect(m_thumbnailRetry, &QTimer::timeout, this, &ClipboardPage::retryThumbnails);

    m_search->setPlaceholderText(tr("Search history"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);

    auto *clearButton = new QPushButton(tr("Clear all"), this);
    clearButton->setFocusPolicy(Qt::NoFocus);
    clearButton->setToolTip(tr("Clears Klipper's history. Pinned items are kept."));

    auto *header = new QHBoxLayout;
    header->addWidget(m_search, 1);
    header->addWidget(clearButton);

    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    // No spacing: the list shrinks the painted box by it but not the item
    // widget, which pushes content off-centre. The delegate insets the box instead.
    m_list->setSpacing(0);
    m_list->setItemDelegate(new EntryBackgroundDelegate(m_list));

    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setEnabled(false);
    m_empty->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 6, 4, 4);
    layout->addLayout(header);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_empty, 1);

    connect(m_search, &QLineEdit::textChanged, this, &ClipboardPage::applyFilter);
    connect(clearButton, &QPushButton::clicked, this, &ClipboardPage::clearAll);
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        pick(m_list->row(item));
    });
    connect(m_store, &KlipperStore::changed, this, [this] {
        refresh();
    });
    refresh();
}

void ClipboardPage::reset()
{
    m_search->clear();
    m_thumbnailRetries = 0;
    refresh(m_missingThumbnail);
    applyFilter();
}

void ClipboardPage::focusSearch()
{
    m_search->setFocus();
}

void ClipboardPage::refresh(bool force)
{
    QList<Entry> entries;
    QString signature;
    const auto pins = m_pins->pins();
    for (const Pin &pin : pins) {
        Entry entry;
        entry.item.id = pin.id;
        entry.item.text = pin.text;
        entry.pinnedFormats = pin.formats;
        entry.pinned = true;
        entries.append(entry);
        signature += QLatin1Char('p') + pin.id;
    }
    const auto items = m_store->items();
    for (const ClipItem &item : items) {
        if (m_pins->isPinned(item.id) || m_pins->isHidden(item.id, item.lastUsed)) {
            continue;
        }
        Entry entry;
        entry.item = item;
        entries.append(entry);
        signature += item.id + QString::number(item.lastUsed, 'f', 3) + (item.imagePath.isEmpty() ? QLatin1Char('-') : QLatin1Char('+'));
    }
    if (!force && signature == m_signature) {
        return; // Rebuilding would lose the scroll position and selection.
    }
    m_signature = signature;
    m_entries = entries;

    m_list->clear();
    m_missingThumbnail = false;
    for (const Entry &entry : std::as_const(m_entries)) {
        auto *row = new QListWidgetItem(m_list);
        QWidget *card = createCard(entry);
        row->setSizeHint(card->sizeHint());
        m_list->setItemWidget(row, card);
    }
    applyFilter();

    if (!m_missingThumbnail) {
        m_thumbnailRetries = 0;
    } else if (m_thumbnailRetries < ThumbnailMaxRetries) {
        ++m_thumbnailRetries;
        m_thumbnailRetry->start();
    }
}

void ClipboardPage::retryThumbnails()
{
    // Rebuilding resets these, and the user may be mid-navigation.
    const int row = m_list->currentRow();
    const int scroll = m_list->verticalScrollBar()->value();
    m_store->reload();
    refresh(true);
    if (row >= 0 && row < m_list->count() && !m_list->isRowHidden(row)) {
        m_list->setCurrentRow(row);
    }
    m_list->verticalScrollBar()->setValue(scroll);
}

QPixmap ClipboardPage::thumbnail(const Entry &entry)
{
    const auto cached = m_thumbnails.constFind(entry.item.id);
    if (cached != m_thumbnails.constEnd()) {
        return cached.value();
    }
    QImage image;
    if (entry.pinned) {
        for (auto it = entry.pinnedFormats.begin(); it != entry.pinnedFormats.end() && image.isNull(); ++it) {
            if (it.key().startsWith(QLatin1String("image/"))) {
                image = QImage::fromData(it.value());
            }
        }
    } else if (!entry.item.imagePath.isEmpty()) {
        QImageReader reader(entry.item.imagePath);
        reader.setDecideFormatFromContent(true);
        image = reader.read();
    }
    if (image.isNull()) {
        // Klipper can add the row before its image is attached or its file
        // is written, which shows up as either a failed read or a blank entry
        // with no image at all. Don't remember it; the retry timer looks again.
        if (!entry.pinned && (!entry.item.imagePath.isEmpty() || entry.item.text.trimmed().isEmpty())) {
            m_missingThumbnail = true;
        }
        return {};
    }
    // Scaled for the highest-density screen, so it stays sharp at fractional scales.
    const qreal scale = qApp->devicePixelRatio();
    const QSize bounds = QSizeF(PreviewWidth * scale, ThumbnailHeight * scale).toSize();
    const qreal oversize = qMax(qreal(image.width()) / PreviewWidth, qreal(image.height()) / ThumbnailHeight);
    if (oversize > scale) {
        image = image.scaled(bounds, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        image.setDevicePixelRatio(scale);
    } else if (oversize > 1) {
        image.setDevicePixelRatio(oversize); // Fits on-screen without resampling.
    }
    const QPixmap pixmap = QPixmap::fromImage(image);
    m_thumbnails.insert(entry.item.id, pixmap);
    return pixmap;
}

QWidget *ClipboardPage::createCard(const Entry &entry)
{
    auto *card = new QWidget;
    auto *content = new QLabel(card);
    content->setAttribute(Qt::WA_TransparentForMouseEvents);
    content->setTextFormat(Qt::PlainText);

    const QPixmap image = thumbnail(entry);
    if (!image.isNull()) {
        content->setPixmap(image);
    } else if (entry.item.text.trimmed().isEmpty()) {
        content->setText(tr("(no preview)"));
    } else {
        content->setText(previewText(entry.item.text, font()));
    }

    auto *pinButton = cardButton(entry.pinned ? "window-unpin" : "window-pin", entry.pinned ? tr("Unpin") : tr("Pin so it survives Clear all"), card);
    connect(pinButton, &QToolButton::clicked, this, [this, entry] {
        // Queued because refreshing deletes this button.
        QMetaObject::invokeMethod(this, [this, entry] { togglePin(entry); }, Qt::QueuedConnection);
    });

    // Side by side, because a vertical stack would set a minimum row height
    // and pad out every single-line entry.
    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(CardPaddingX, CardPaddingY, CardPaddingX, CardPaddingY);
    layout->setSpacing(4);
    layout->addWidget(content, 1, Qt::AlignVCenter | Qt::AlignLeft);
    layout->addWidget(pinButton, 0, Qt::AlignTop);
    if (!entry.pinned) {
        auto *removeButton = cardButton("window-close", tr("Hide from ClipWin only. It stays in Klipper's history until Clear all."), card);
        connect(removeButton, &QToolButton::clicked, this, [this, entry] {
            QMetaObject::invokeMethod(this, [this, entry] { removeEntry(entry); }, Qt::QueuedConnection);
        });
        layout->addWidget(removeButton, 0, Qt::AlignTop);
    }
    return card;
}

void ClipboardPage::applyFilter()
{
    const QString needle = m_search->text().trimmed();
    int firstVisible = -1;
    for (int row = 0; row < m_entries.size(); ++row) {
        const bool match = needle.isEmpty() || m_entries.at(row).item.text.contains(needle, Qt::CaseInsensitive);
        m_list->setRowHidden(row, !match);
        if (match && firstVisible < 0) {
            firstVisible = row;
        }
    }
    m_list->setCurrentRow(firstVisible);
    m_list->setVisible(firstVisible >= 0);
    m_empty->setVisible(firstVisible < 0);
}

void ClipboardPage::moveCurrent(int direction)
{
    for (int row = m_list->currentRow() + direction; row >= 0 && row < m_entries.size(); row += direction) {
        if (!m_list->isRowHidden(row)) {
            m_list->setCurrentRow(row);
            return;
        }
    }
}

void ClipboardPage::pick(int row)
{
    if (row < 0 || row >= m_entries.size()) {
        return;
    }
    const Entry &entry = m_entries.at(row);
    Q_EMIT picked(toMimeData(entry.pinned ? entry.pinnedFormats : m_store->formats(entry.item), entry.item.text));
}

void ClipboardPage::togglePin(const Entry &entry)
{
    if (entry.pinned) {
        m_pins->unpin(entry.item.id);
    } else {
        m_pins->pin(entry.item.id, entry.item.text, m_store->formats(entry.item));
    }
    refresh(true);
}

void ClipboardPage::removeEntry(const Entry &entry)
{
    m_pins->hide(entry.item.id, entry.item.lastUsed);
    refresh(true);
}

void ClipboardPage::clearAll()
{
    m_store->clearHistory();
    m_pins->clearHidden();
}

bool ClipboardPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        switch (static_cast<QKeyEvent *>(event)->key()) {
        case Qt::Key_Down:
            moveCurrent(1);
            return true;
        case Qt::Key_Up:
            moveCurrent(-1);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            pick(m_list->currentRow());
            return true;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}
