#pragma once

#include <QList>
#include <QMap>
#include <QObject>
#include <QString>

class QMimeData;
class QTimer;

using ClipFormats = QMap<QString, QByteArray>;

struct ClipItem {
    QString id;
    QString text;
    double lastUsed = 0;
    QString imagePath; // Empty when the item has no image format.
};

/// Read-only view of Klipper's history. Reads the database because D-Bus only
/// exposes text; falls back to D-Bus text if the schema is not one it knows
/// or the database keeps failing.
class KlipperStore : public QObject
{
    Q_OBJECT

public:
    explicit KlipperStore(QObject *parent = nullptr);
    ~KlipperStore() override = default;

    QList<ClipItem> items() const;
    ClipFormats formats(const ClipItem &item) const;
    virtual void clearHistory();

    /// Klipper's change signals are ignored unless watching. Whoever turns this
    /// on reloads first, so nothing is read for a popup nobody is looking at.
    void setWatching(bool watching);

public Q_SLOTS:
    void reload();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void scheduleReload();

private:
    enum class DatabaseLoad {
        Loaded,
        Unavailable, // Absent, or a schema this version doesn't know.
        Failed, // Possibly only busy, so worth trying again.
    };

    DatabaseLoad loadFromDatabase();
    void loadFromDBus();

    QList<ClipItem> m_items;
    QString m_basePath;
    QTimer *m_debounce;
    int m_databaseFailures = 0;
    bool m_textOnly = false;
    bool m_watching = false;
};
