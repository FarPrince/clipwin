#pragma once

#include "klipperstore.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

struct Pin {
    QString id;
    QString text;
    ClipFormats formats;
    qint64 pinnedAt = 0;
};

/// Pins are private copies, so they outlive Klipper's history. "Hidden" entries
/// only affect this popup; Klipper has no API for removing a single item.
/// "Kept" entries were unpinned after Klipper had already dropped them. Klipper
/// has no API for adding one back either, so they live here until Clear all.
class PinStore
{
public:
    PinStore();

    QList<Pin> pins() const; // Newest first.
    bool isPinned(const QString &id) const;
    void pin(const QString &id, const QString &text, const ClipFormats &formats);
    /// With keepCopy the entry moves to the kept list instead of being deleted.
    void unpin(const QString &id, bool keepCopy = false);

    QList<Pin> kept() const; // Most recently unpinned first.
    void forgetKept(const QString &id);
    void clearKept();

    void hide(const QString &id, double lastUsed);
    bool isHidden(const QString &id, double lastUsed) const;
    void clearHidden();

private:
    QString pinPath(const QString &id) const;
    QString keptPath(const QString &id) const;
    QList<Pin> loadEntries(const QString &subdirectory) const;
    void loadHidden();
    void saveHidden() const;

    QString m_dir;
    QList<Pin> m_pins;
    QList<Pin> m_kept;
    QHash<QString, double> m_hidden;
};
