#pragma once

#include <QWidget>

class QMimeData;
class QQuickWidget;
class QVBoxLayout;

class EmojiPage : public QWidget
{
    Q_OBJECT

public:
    explicit EmojiPage(QWidget *parent = nullptr);

    void reset();
    void activate(); // Loads the QML on first use.

Q_SIGNALS:
    void picked(QMimeData *data);

private Q_SLOTS:
    void onPicked(const QString &emoji);

private:
    void load();

    QVBoxLayout *m_layout;
    QQuickWidget *m_view;
    bool m_loaded = false;
    bool m_failed = false;
};
