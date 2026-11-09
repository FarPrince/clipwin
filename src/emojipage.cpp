#include "emojipage.h"

#include <QLabel>
#include <QMimeData>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWidget>
#include <QVBoxLayout>

EmojiPage::EmojiPage(QWidget *parent)
    : QWidget(parent)
    , m_layout(new QVBoxLayout(this))
    , m_view(new QQuickWidget(this))
{
    // The view must exist before the top-level window is created. Adding one
    // later makes Qt rebuild the window for GPU rendering, which reassigns the
    // Wayland surface's role and is a fatal protocol error on a layer surface.
    // Only the QML itself is loaded lazily.
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_view->setClearColor(palette().window().color());
    m_layout->addWidget(m_view);
}

void EmojiPage::load()
{
    m_loaded = true;
    m_view->setSource(QUrl(QStringLiteral("qrc:/qml/EmojiPage.qml")));

    if (m_view->status() != QQuickWidget::Ready) {
        // org.kde.plasma.emoji is a private module and may change with Plasma.
        // Keep the failure on this tab so Clipboard and Symbols still work.
        QStringList details;
        const auto errors = m_view->errors();
        for (const QQmlError &error : errors) {
            details << error.toString();
        }
        qWarning("Emoji page failed to load: %s", qPrintable(details.join(QLatin1Char('\n'))));
        m_view->hide();
        m_failed = true;
        auto *label = new QLabel(tr("Emoji aren't available.\nPlasma's emoji module could not be loaded."), this);
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
        m_layout->addWidget(label);
        return;
    }

    connect(m_view->rootObject(), SIGNAL(picked(QString)), this, SLOT(onPicked(QString)));
}

void EmojiPage::activate()
{
    if (!m_loaded) {
        load();
    }
    if (!m_failed) {
        m_view->setFocus();
        QMetaObject::invokeMethod(m_view->rootObject(), "focusSearch");
    }
}

void EmojiPage::reset()
{
    if (m_loaded && !m_failed) {
        QMetaObject::invokeMethod(m_view->rootObject(), "reset");
    }
}

void EmojiPage::onPicked(const QString &emoji)
{
    auto *data = new QMimeData;
    data->setText(emoji);
    Q_EMIT picked(data);
}
