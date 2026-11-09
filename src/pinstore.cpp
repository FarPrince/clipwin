#include "pinstore.h"

#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

namespace
{
constexpr auto PrivateDir = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
constexpr auto PrivateFile = QFile::ReadOwner | QFile::WriteOwner;

// Clipboard contents can be sensitive, so the file is never world-readable.
void writePrivate(const QString &path, const QByteArray &bytes)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(bytes);
        if (file.commit()) {
            QFile::setPermissions(path, PrivateFile);
        }
    }
}
}

PinStore::PinStore()
    : m_dir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/clipwin"))
{
    QDir().mkpath(m_dir + QStringLiteral("/pins"));
    QFile::setPermissions(m_dir, PrivateDir);
    QFile::setPermissions(m_dir + QStringLiteral("/pins"), PrivateDir);
    QDir().mkpath(m_dir + QStringLiteral("/kept"));
    QFile::setPermissions(m_dir + QStringLiteral("/kept"), PrivateDir);
    m_pins = loadEntries(QStringLiteral("pins"));
    m_kept = loadEntries(QStringLiteral("kept"));
    loadHidden();
}

QString PinStore::pinPath(const QString &id) const
{
    return m_dir + QStringLiteral("/pins/") + id + QStringLiteral(".pin");
}

QString PinStore::keptPath(const QString &id) const
{
    return m_dir + QStringLiteral("/kept/") + id + QStringLiteral(".pin");
}

QList<Pin> PinStore::loadEntries(const QString &subdirectory) const
{
    QList<Pin> entries;
    const auto files = QDir(m_dir + QLatin1Char('/') + subdirectory).entryInfoList({QStringLiteral("*.pin")}, QDir::Files);
    for (const QFileInfo &info : files) {
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        QDataStream in(&file);
        in.setVersion(QDataStream::Qt_6_5);
        Pin pin;
        pin.id = info.completeBaseName();
        in >> pin.text >> pin.formats >> pin.pinnedAt;
        if (in.status() == QDataStream::Ok) {
            entries.append(pin);
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Pin &a, const Pin &b) {
        return a.pinnedAt > b.pinnedAt;
    });
    return entries;
}

QList<Pin> PinStore::pins() const
{
    return m_pins;
}

bool PinStore::isPinned(const QString &id) const
{
    return std::any_of(m_pins.begin(), m_pins.end(), [&](const Pin &pin) {
        return pin.id == id;
    });
}

void PinStore::pin(const QString &id, const QString &text, const ClipFormats &formats)
{
    if (isPinned(id)) {
        return;
    }
    forgetKept(id);
    Pin pin{id, text, formats, QDateTime::currentMSecsSinceEpoch()};
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_5);
    out << pin.text << pin.formats << pin.pinnedAt;
    writePrivate(pinPath(id), bytes);
    m_pins.prepend(pin);
}

void PinStore::unpin(const QString &id, bool keepCopy)
{
    if (keepCopy) {
        for (Pin pin : std::as_const(m_pins)) {
            if (pin.id != id) {
                continue;
            }
            // Re-stamped, because the kept list is ordered by time of unpinning.
            pin.pinnedAt = QDateTime::currentMSecsSinceEpoch();
            QByteArray bytes;
            QDataStream out(&bytes, QIODevice::WriteOnly);
            out.setVersion(QDataStream::Qt_6_5);
            out << pin.text << pin.formats << pin.pinnedAt;
            writePrivate(keptPath(id), bytes);
            m_kept.prepend(pin);
            break;
        }
    }
    QFile::remove(pinPath(id));
    m_pins.removeIf([&](const Pin &pin) {
        return pin.id == id;
    });
}

QList<Pin> PinStore::kept() const
{
    return m_kept;
}

void PinStore::forgetKept(const QString &id)
{
    QFile::remove(keptPath(id));
    m_kept.removeIf([&](const Pin &pin) {
        return pin.id == id;
    });
}

void PinStore::clearKept()
{
    for (const Pin &pin : std::as_const(m_kept)) {
        QFile::remove(keptPath(pin.id));
    }
    m_kept.clear();
}

void PinStore::loadHidden()
{
    QFile file(m_dir + QStringLiteral("/hidden.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        m_hidden.insert(it.key(), it.value().toDouble());
    }
}

void PinStore::saveHidden() const
{
    QJsonObject object;
    for (auto it = m_hidden.begin(); it != m_hidden.end(); ++it) {
        object.insert(it.key(), it.value());
    }
    writePrivate(m_dir + QStringLiteral("/hidden.json"), QJsonDocument(object).toJson(QJsonDocument::Compact));
}

void PinStore::hide(const QString &id, double lastUsed)
{
    m_hidden.insert(id, lastUsed);
    saveHidden();
}

bool PinStore::isHidden(const QString &id, double lastUsed) const
{
    // Ids are content hashes, so copying the same thing again reuses the id.
    // A newer lastUsed means a fresh copy, which should reappear.
    const auto it = m_hidden.constFind(id);
    return it != m_hidden.constEnd() && lastUsed <= it.value();
}

void PinStore::clearHidden()
{
    m_hidden.clear();
    saveHidden();
}
