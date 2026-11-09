#pragma once

#include <QColor>
#include <QJsonObject>
#include <QObject>
#include <QString>

class QDBusVariant;

/// The Material 3 Expressive scheme, seeded from the desktop accent and
/// following its light or dark preference live.
class ColorScheme : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString json READ json NOTIFY jsonChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion CONSTANT)

public:
    explicit ColorScheme(QObject *parent = nullptr);

    QString json() const;
    bool reducedMotion() const;

    /// Material role name to "#aarrggbb", in the format M3E's Scheme reads.
    static QJsonObject generate(const QColor &seed, bool dark);

Q_SIGNALS:
    void jsonChanged();

private Q_SLOTS:
    void onSettingChanged(const QString &group, const QString &key, const QDBusVariant &value);

private:
    void reload();

    QString m_json;
};
