#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QStringList>

#include <memory>

class KCharSelect;
class QComboBox;
class QLineEdit;
class QTableView;

/// KCharSelect's sections, blocks, search and Unicode names as a flat list for
/// a QML grid. KCharSelect is a QWidget and can't sit in a Quick window, so one
/// is kept here, never shown, purely as the data source.
class CharacterModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QStringList sections READ sections CONSTANT)
    Q_PROPERTY(QStringList blocks READ blocks NOTIFY blocksChanged)
    Q_PROPERTY(int sectionIndex READ sectionIndex WRITE setSectionIndex NOTIFY contentsChanged)
    Q_PROPERTY(int blockIndex READ blockIndex WRITE setBlockIndex NOTIFY contentsChanged)
    Q_PROPERTY(int revision READ revision NOTIFY contentsChanged)

public:
    explicit CharacterModel(QObject *parent = nullptr);
    ~CharacterModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QStringList sections() const;
    QStringList blocks() const;
    int sectionIndex() const;
    int blockIndex() const;
    int revision() const;
    void setSectionIndex(int index);
    void setBlockIndex(int index);

    /// Returns to "All" with no search, each time the popup opens.
    Q_INVOKABLE void reset();
    /// Follows KCharSelect in only searching by itself from three characters.
    Q_INVOKABLE void setSearch(const QString &text);
    /// Searches now, for one or two typed characters.
    Q_INVOKABLE void runSearch();
    /// The row of the exclamation mark, or 0 when it isn't listed.
    Q_INVOKABLE int startRow() const;
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE QString categoryAt(int row) const;
    Q_INVOKABLE QString glyphAt(int row) const;

Q_SIGNALS:
    void contentsChanged();
    void blocksChanged();

private:
    struct Row {
        char32_t codePoint;
        int sourceIndex; // Position in KCharSelect's table, which still has control characters.
    };

    void resync();

    std::unique_ptr<KCharSelect> m_select;
    QLineEdit *m_search = nullptr;
    QTableView *m_table = nullptr;
    QComboBox *m_section = nullptr;
    QComboBox *m_block = nullptr;
    QList<Row> m_rows;
    mutable QHash<char32_t, QString> m_names; // Parsed from HTML, and every visible cell asks.
    int m_revision = 0;
    int m_savedSection = 0;
    int m_savedBlock = 0;
    bool m_batching = false;
};
