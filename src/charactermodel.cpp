#include "charactermodel.h"

#include <KCharSelect>

#include <QComboBox>
#include <QLineEdit>
#include <QRegularExpression>
#include <QTableView>
#include <QTextDocumentFragment>

#include <iterator>

namespace
{
constexpr int AutoSearchLength = 3;

// Indexed by QChar::Category, whose values are fixed by Qt's binary compatibility.
const char *const CategoryNames[] = {
    "Mark, Non-spacing",        "Mark, Spacing Combining", "Mark, Enclosing",    "Number, Decimal Digit",
    "Number, Letter",           "Number, Other",           "Separator, Space",   "Separator, Line",
    "Separator, Paragraph",     "Other, Control",          "Other, Format",      "Other, Surrogate",
    "Other, Private Use",       "Other, Not Assigned",     "Letter, Uppercase",  "Letter, Lowercase",
    "Letter, Titlecase",        "Letter, Modifier",        "Letter, Other",      "Punctuation, Connector",
    "Punctuation, Dash",        "Punctuation, Open",       "Punctuation, Close", "Punctuation, Initial Quote",
    "Punctuation, Final Quote", "Punctuation, Other",      "Symbol, Math",       "Symbol, Currency",
    "Symbol, Modifier",         "Symbol, Other",
};
}

CharacterModel::CharacterModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_select(std::make_unique<KCharSelect>(nullptr, nullptr, KCharSelect::SearchLine | KCharSelect::BlockCombos | KCharSelect::CharacterTable))
{
    m_select->setAllPlanesEnabled(true);
    m_search = m_select->findChild<QLineEdit *>();
    m_table = m_select->findChild<QTableView *>();

    // Its font combo also exists, explicitly hidden, so it's skipped here.
    const auto combos = m_select->findChildren<QComboBox *>();
    for (QComboBox *combo : combos) {
        if (combo->isHidden()) {
            continue;
        }
        if (!m_section) {
            m_section = combo;
        } else if (!m_block) {
            m_block = combo;
        }
    }

    connect(m_select.get(), &KCharSelect::displayedCharsChanged, this, &CharacterModel::resync);
    reset();
}

CharacterModel::~CharacterModel() = default;

int CharacterModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant CharacterModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) {
        return {};
    }
    if (role == Qt::DisplayRole) {
        return glyphAt(index.row());
    }
    if (role == Qt::ToolTipRole) {
        return nameAt(index.row());
    }
    return {};
}

QHash<int, QByteArray> CharacterModel::roleNames() const
{
    return {{Qt::DisplayRole, "display"}, {Qt::ToolTipRole, "toolTip"}};
}

QStringList CharacterModel::sections() const
{
    QStringList names;
    for (int i = 0; m_section && i < m_section->count(); ++i) {
        names << m_section->itemText(i);
    }
    return names;
}

QStringList CharacterModel::blocks() const
{
    QStringList names;
    for (int i = 0; m_block && i < m_block->count(); ++i) {
        names << m_block->itemText(i);
    }
    return names;
}

int CharacterModel::sectionIndex() const
{
    return m_section ? m_section->currentIndex() : 0;
}

int CharacterModel::blockIndex() const
{
    return m_block ? m_block->currentIndex() : 0;
}

int CharacterModel::revision() const
{
    return m_revision;
}

void CharacterModel::setSectionIndex(int index)
{
    if (!m_section || index == m_section->currentIndex()) {
        return;
    }
    m_batching = true;
    m_section->setCurrentIndex(index);
    m_batching = false;
    Q_EMIT blocksChanged();
    resync();
}

void CharacterModel::setBlockIndex(int index)
{
    if (m_block && index != m_block->currentIndex()) {
        m_block->setCurrentIndex(index);
    }
}

void CharacterModel::reset()
{
    const bool atDefaults = !m_rows.isEmpty() && (!m_search || m_search->text().isEmpty()) && sectionIndex() == 0 && blockIndex() == 0;
    if (atDefaults) {
        m_savedSection = m_savedBlock = 0;
        return; // Every open lands here, and the list is thousands of rows.
    }
    m_batching = true;
    if (m_search) {
        m_search->clear();
    }
    if (m_section) {
        m_section->setCurrentIndex(0);
    }
    if (m_block) {
        m_block->setCurrentIndex(0);
    }
    m_savedSection = m_savedBlock = 0;
    m_batching = false;
    Q_EMIT blocksChanged();
    resync();
}

void CharacterModel::setSearch(const QString &text)
{
    if (!m_search || text == m_search->text()) {
        return;
    }
    const bool wasEmpty = m_search->text().isEmpty();
    if (wasEmpty) {
        m_savedSection = sectionIndex();
        m_savedBlock = blockIndex();
    }
    if (!text.isEmpty()) {
        m_search->setText(text);
        return;
    }
    // Leaving search makes KCharSelect jump to the selected character's own
    // section, so the filters are put back to what they were.
    m_batching = true;
    m_search->clear();
    if (m_section) {
        m_section->setCurrentIndex(m_savedSection);
    }
    if (m_block) {
        m_block->setCurrentIndex(m_savedBlock);
    }
    m_batching = false;
    Q_EMIT blocksChanged();
    resync();
}

void CharacterModel::runSearch()
{
    if (m_search && !m_search->text().isEmpty() && m_search->text().size() < AutoSearchLength) {
        Q_EMIT m_search->returnPressed();
    }
}

void CharacterModel::resync()
{
    if (m_batching) {
        return;
    }
    beginResetModel();
    m_rows.clear();
    const QList<uint> codePoints = m_select->displayedCodePoints();
    m_rows.reserve(codePoints.size());
    for (int i = 0; i < codePoints.size(); ++i) {
        const char32_t codePoint = codePoints.at(i);
        if (QChar::isPrint(codePoint)) { // Control characters shouldn't paste.
            m_rows.append({codePoint, i});
        }
    }
    endResetModel();
    ++m_revision;
    Q_EMIT contentsChanged();
}

int CharacterModel::startRow() const
{
    for (int row = 0; row < m_rows.size(); ++row) {
        if (m_rows.at(row).codePoint == U'!') {
            return row;
        }
    }
    return 0;
}

QString CharacterModel::glyphAt(int row) const
{
    if (row < 0 || row >= m_rows.size()) {
        return {};
    }
    const char32_t codePoint = m_rows.at(row).codePoint;
    return QString::fromUcs4(&codePoint, 1);
}

QString CharacterModel::nameAt(int row) const
{
    const QAbstractItemModel *model = m_table ? m_table->model() : nullptr;
    if (!model || row < 0 || row >= m_rows.size() || model->columnCount() == 0) {
        return {};
    }
    const char32_t codePoint = m_rows.at(row).codePoint;
    if (const auto known = m_names.constFind(codePoint); known != m_names.constEnd()) {
        return known.value();
    }
    // KCharSelect has no public name lookup, but its tooltip is
    // "<glyph><br />NAME<br />code points...".
    static const QRegularExpression lineBreak(QStringLiteral("<br\\s*/?>"));
    const int columns = model->columnCount();
    const int source = m_rows.at(row).sourceIndex;
    const QString tooltip = model->data(model->index(source / columns, source % columns), Qt::ToolTipRole).toString();
    const QString name = QTextDocumentFragment::fromHtml(tooltip.section(lineBreak, 1, 1)).toPlainText().trimmed();
    if (!name.isEmpty()) {
        m_names.insert(codePoint, name);
    }
    return name;
}

QString CharacterModel::categoryAt(int row) const
{
    if (row < 0 || row >= m_rows.size()) {
        return {};
    }
    const auto category = static_cast<size_t>(QChar::category(m_rows.at(row).codePoint));
    return category < std::size(CategoryNames) ? QString::fromLatin1(CategoryNames[category]) : QString();
}
