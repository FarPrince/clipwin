#include "klipperstore.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFile>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>

namespace
{
constexpr int KnownSchemaVersion = 3;
constexpr int DebounceMs = 120; // Klipper signals before its commit is visible.
constexpr int MaxDatabaseFailures = 3;
constexpr int DBusTimeoutMs = 1000; // A hung plasmashell mustn't freeze the popup for long.

const QString Service = QStringLiteral("org.kde.klipper");
const QString Path = QStringLiteral("/klipper");
const QString Interface = QStringLiteral("org.kde.klipper.klipper");
const QString ConnectionName = QStringLiteral("klipper-readonly");

QSqlDatabase openReadOnly(const QString &file, const QString &connection)
{
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
    db.setDatabaseName(file);
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=500"));
    db.open();
    return db;
}

// Ids and blob names become path components, so only plain names are trusted.
bool isPlainName(const QString &name)
{
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9_-]+$"));
    return plain.match(name).hasMatch();
}
}

KlipperStore::KlipperStore(QObject *parent)
    : QObject(parent)
    , m_basePath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/klipper"))
    , m_debounce(new QTimer(this))
{
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(DebounceMs);
    connect(m_debounce, &QTimer::timeout, this, &KlipperStore::reload);
    QDBusConnection::sessionBus().connect(Service, Path, Interface, QStringLiteral("clipboardHistoryUpdated"), this, SLOT(scheduleReload()));
    reload();
}

QList<ClipItem> KlipperStore::items() const
{
    return m_items;
}

void KlipperStore::setWatching(bool watching)
{
    m_watching = watching;
    if (!watching) {
        m_debounce->stop();
    }
}

void KlipperStore::scheduleReload()
{
    if (m_watching) {
        m_debounce->start();
    }
}

void KlipperStore::reload()
{
    const DatabaseLoad result = loadFromDatabase();
    if (result == DatabaseLoad::Loaded) {
        m_databaseFailures = 0;
        m_textOnly = false;
    } else if (result == DatabaseLoad::Failed && ++m_databaseFailures < MaxDatabaseFailures) {
        // D-Bus entries have other ids, which would bring back entries the user
        // hid, so a brief failure keeps the list it has.
        scheduleReload();
    } else {
        m_textOnly = true;
        loadFromDBus();
    }
    Q_EMIT changed();
}

KlipperStore::DatabaseLoad KlipperStore::loadFromDatabase()
{
    const QString file = m_basePath + QStringLiteral("/history3.sqlite");
    if (!QFile::exists(file)) {
        return DatabaseLoad::Unavailable;
    }

    QList<ClipItem> loaded;
    DatabaseLoad result = DatabaseLoad::Failed;
    {
        QSqlDatabase db = openReadOnly(file, ConnectionName);
        if (db.isOpen()) {
            QSqlQuery version(db);
            if (version.exec(QStringLiteral("SELECT db_version FROM version"))) {
                if (!version.next() || version.value(0).toInt() != KnownSchemaVersion) {
                    result = DatabaseLoad::Unavailable;
                } else {
                    QSqlQuery query(db);
                    if (query.exec(QStringLiteral("SELECT m.uuid, m.text, m.last_used_time, "
                                                  "(SELECT a.data_uuid FROM aux a WHERE a.uuid = m.uuid AND a.mimetype LIKE 'image/%' "
                                                  " ORDER BY a.mimetype = 'image/png' DESC LIMIT 1) "
                                                  "FROM main m ORDER BY m.last_used_time DESC, m.added_time DESC"))) {
                        while (query.next()) {
                            ClipItem item;
                            item.id = query.value(0).toString();
                            if (!isPlainName(item.id)) {
                                continue;
                            }
                            item.text = query.value(1).toString();
                            item.lastUsed = query.value(2).toDouble();
                            const QString image = query.value(3).toString();
                            if (isPlainName(image)) {
                                item.imagePath = m_basePath + QStringLiteral("/data/") + item.id + QLatin1Char('/') + image;
                            }
                            loaded.append(item);
                        }
                        if (!query.lastError().isValid()) {
                            result = DatabaseLoad::Loaded;
                        }
                    }
                }
            }
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(ConnectionName);

    if (result == DatabaseLoad::Loaded) {
        m_items = loaded;
    }
    return result;
}

void KlipperStore::loadFromDBus()
{
    const auto message = QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("getClipboardHistoryMenu"));
    const QDBusReply<QStringList> reply = QDBusConnection::sessionBus().call(message, QDBus::Block, DBusTimeoutMs);
    m_items.clear();
    if (!reply.isValid()) {
        return;
    }
    for (const QString &text : reply.value()) {
        ClipItem item;
        item.id = QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha1).toHex());
        item.text = text;
        m_items.append(item);
    }
}

ClipFormats KlipperStore::formats(const ClipItem &item) const
{
    ClipFormats result;
    if (!m_textOnly && isPlainName(item.id)) {
        QSqlDatabase db = openReadOnly(m_basePath + QStringLiteral("/history3.sqlite"), ConnectionName + QStringLiteral("-formats"));
        if (db.isOpen()) {
            QSqlQuery query(db);
            query.prepare(QStringLiteral("SELECT mimetype, data_uuid FROM aux WHERE uuid = ?"));
            query.addBindValue(item.id);
            if (query.exec()) {
                while (query.next()) {
                    if (!isPlainName(query.value(1).toString())) {
                        continue;
                    }
                    QFile blob(m_basePath + QStringLiteral("/data/") + item.id + QLatin1Char('/') + query.value(1).toString());
                    if (blob.open(QIODevice::ReadOnly)) {
                        result.insert(query.value(0).toString(), blob.readAll());
                    }
                }
            }
            query.finish();
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(ConnectionName + QStringLiteral("-formats"));

    if (result.isEmpty() && !item.text.isEmpty()) {
        result.insert(QStringLiteral("text/plain;charset=utf-8"), item.text.toUtf8());
    }
    return result;
}

void KlipperStore::clearHistory()
{
    QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("clearClipboardHistory")));
}
