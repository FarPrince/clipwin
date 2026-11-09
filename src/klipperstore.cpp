#include "klipperstore.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>

namespace
{
constexpr int KnownSchemaVersion = 3;
constexpr int DebounceMs = 120; // Klipper signals before its commit is visible.

const QString Service = QStringLiteral("org.kde.klipper");
const QString Path = QStringLiteral("/klipper");
const QString Interface = QStringLiteral("org.kde.klipper.klipper");
const QString ConnectionName = QStringLiteral("klipper-readonly");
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

void KlipperStore::scheduleReload()
{
    m_debounce->start();
}

void KlipperStore::reload()
{
    m_textOnly = !loadFromDatabase();
    if (m_textOnly) {
        loadFromDBus();
    }
    Q_EMIT changed();
}

bool KlipperStore::loadFromDatabase()
{
    const QString file = m_basePath + QStringLiteral("/history3.sqlite");
    if (!QFile::exists(file)) {
        return false;
    }

    QList<ClipItem> loaded;
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), ConnectionName);
        db.setDatabaseName(file);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=500"));
        if (db.open()) {
            QSqlQuery version(db);
            if (version.exec(QStringLiteral("SELECT db_version FROM version")) && version.next() && version.value(0).toInt() == KnownSchemaVersion) {
                QSqlQuery query(db);
                ok =
                    query.exec(QStringLiteral("SELECT m.uuid, m.text, m.last_used_time, "
                                              "(SELECT a.data_uuid FROM aux a WHERE a.uuid = m.uuid AND a.mimetype LIKE 'image/%' "
                                              " ORDER BY a.mimetype = 'image/png' DESC LIMIT 1) "
                                              "FROM main m ORDER BY m.last_used_time DESC, m.added_time DESC"));
                while (ok && query.next()) {
                    ClipItem item;
                    item.id = query.value(0).toString();
                    item.text = query.value(1).toString();
                    item.lastUsed = query.value(2).toDouble();
                    const QString image = query.value(3).toString();
                    if (!image.isEmpty()) {
                        item.imagePath = m_basePath + QStringLiteral("/data/") + item.id + QLatin1Char('/') + image;
                    }
                    loaded.append(item);
                }
            }
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(ConnectionName);

    if (ok) {
        m_items = loaded;
    }
    return ok;
}

void KlipperStore::loadFromDBus()
{
    QDBusInterface klipper(Service, Path, Interface);
    const QDBusReply<QStringList> reply = klipper.call(QStringLiteral("getClipboardHistoryMenu"));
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
    if (!m_textOnly) {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), ConnectionName + QStringLiteral("-formats"));
        db.setDatabaseName(m_basePath + QStringLiteral("/history3.sqlite"));
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=500"));
        if (db.open()) {
            QSqlQuery query(db);
            query.prepare(QStringLiteral("SELECT mimetype, data_uuid FROM aux WHERE uuid = ?"));
            query.addBindValue(item.id);
            if (query.exec()) {
                while (query.next()) {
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
    QDBusInterface klipper(Service, Path, Interface);
    klipper.call(QDBus::NoBlock, QStringLiteral("clearClipboardHistory"));
}
