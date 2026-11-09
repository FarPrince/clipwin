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
class PinStore
{
public:
    PinStore();

    QList<Pin> pins() const; // Newest first.
    bool isPinned(const QString &id) const;
    void pin(const QString &id, const QString &text, const ClipFormats &formats);
    void unpin(const QString &id);

    void hide(const QString &id, double lastUsed);
    bool isHidden(const QString &id, double lastUsed) const;
    void clearHidden();

private:
    QString pinPath(const QString &id) const;
    void loadPins();
    void loadHidden();
    void saveHidden() const;

    QString m_dir;
    QList<Pin> m_pins;
    QHash<QString, double> m_hidden;
};
