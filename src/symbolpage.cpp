#include "symbolpage.h"

#include "entrydelegate.h"

#include <KCharSelect>

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QFrame>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QTextDocumentFragment>
#include <QVBoxLayout>

#include <algorithm>
#include <iterator>

namespace
{
constexpr int DetailsTextWidth = 260;
constexpr int GlyphPixelSize = 34;
constexpr int GlyphBoxSize = 50;
constexpr int StartingCellSearchRows = 64; // Enough for '!' even in a one-column table.

// Indexed by QChar::Category, whose values are fixed by Qt's binary compatibility.
const char *const CategoryNames[] = {
    "Mark, Non-spacing",    "Mark, Spacing Combining", "Mark, Enclosing",      "Number, Decimal Digit", "Number, Letter",
    "Number, Other",        "Separator, Space",        "Separator, Line",      "Separator, Paragraph",  "Other, Control",
    "Other, Format",        "Other, Surrogate",        "Other, Private Use",   "Other, Not Assigned",   "Letter, Uppercase",
    "Letter, Lowercase",    "Letter, Titlecase",       "Letter, Modifier",     "Letter, Other",         "Punctuation, Connector",
    "Punctuation, Dash",    "Punctuation, Open",       "Punctuation, Close",   "Punctuation, Initial Quote",
    "Punctuation, Final Quote", "Punctuation, Other",  "Symbol, Math",         "Symbol, Currency",      "Symbol, Modifier",
    "Symbol, Other",
};

class CharacterCellDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem cell(option);
        initStyleOption(&cell, index);
        const QString text = cell.text;
        const QRect fullRect = cell.rect;
        const QWidget *widget = cell.widget;
        QStyle *style = widget ? widget->style() : QApplication::style();

        // QTableView has already painted a square selection here; cover it so
        // only the rounded box shows.
        painter->fillRect(fullRect, cell.palette.color(QPalette::Active, QPalette::Base));
        paintEntryBackground(painter, cell, fullRect.adjusted(2, 2, -2, -2));

        painter->save();
        painter->setFont(cell.font);
        const auto role = (cell.state & QStyle::State_Selected) ? QPalette::HighlightedText : QPalette::Text;
        style->drawItemText(painter, fullRect, Qt::AlignCenter, cell.palette, cell.state & QStyle::State_Enabled, text, role);
        painter->restore();
    }
};
}

SymbolPage::SymbolPage(QWidget *parent)
    : QWidget(parent)
    , m_select(new KCharSelect(this, nullptr, KCharSelect::SearchLine | KCharSelect::BlockCombos | KCharSelect::CharacterTable))
    , m_name(new QLabel(this))
    , m_details(new QLabel(this))
    , m_glyph(new QLabel(this))
{
    m_select->setAllPlanesEnabled(true);

    QFont nameFont = m_name->font();
    nameFont.setBold(true);
    m_name->setFont(nameFont);
    m_name->setTextFormat(Qt::PlainText);
    m_details->setTextFormat(Qt::PlainText);

    QFont glyphFont = m_glyph->font();
    glyphFont.setPixelSize(GlyphPixelSize);
    m_glyph->setFont(glyphFont);
    m_glyph->setTextFormat(Qt::PlainText);
    m_glyph->setAlignment(Qt::AlignCenter);
    m_glyph->setFixedSize(GlyphBoxSize, GlyphBoxSize);

    auto *panelText = new QVBoxLayout;
    panelText->setSpacing(1);
    panelText->addStretch();
    panelText->addWidget(m_name);
    panelText->addWidget(m_details);
    panelText->addStretch();

    auto *panel = new QFrame(this);
    panel->setFrameShape(QFrame::StyledPanel);
    auto *panelLayout = new QHBoxLayout(panel);
    panelLayout->setContentsMargins(8, 3, 8, 3);
    panelLayout->addLayout(panelText, 1);
    panelLayout->addWidget(m_glyph);

    m_search = m_select->findChild<QLineEdit *>();
    m_table = m_select->findChild<QTableView *>();

    // Moved out of KCharSelect's layout so they span the popup's full width.
    // Its font combo also exists, explicitly hidden, so it's skipped here.
    auto *filterRow = new QHBoxLayout;
    const auto combos = m_select->findChildren<QComboBox *>();
    for (QComboBox *combo : combos) {
        if (combo->isHidden()) {
            continue;
        }
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(8);
        filterRow->addWidget(combo, 1);
        if (!m_section) {
            m_section = combo;
        }
    }

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 6, 4, 4);
    if (m_search) {
        layout->addWidget(m_search);
    }
    layout->addLayout(filterRow);
    layout->addWidget(m_select, 1);
    layout->addWidget(panel);

    if (m_search) {
        m_search->installEventFilter(this);
    }
    if (m_table) {
        // KCharSelect's own signals only cover double-click and Enter.
        connect(m_table, &QTableView::clicked, this, &SymbolPage::onCellClicked);
        m_table->installEventFilter(this);
        m_table->viewport()->installEventFilter(this);
        m_table->setItemDelegate(new CharacterCellDelegate(m_table));
        m_table->setShowGrid(false);
        m_table->setFrameShape(QFrame::NoFrame);
        m_table->setMouseTracking(true);
        m_table->viewport()->setAttribute(Qt::WA_Hover);
    }
    connect(m_select, &KCharSelect::codePointSelected, this, &SymbolPage::pickCurrent);
    connect(m_select, &KCharSelect::currentCodePointChanged, this, [this] {
        // Queued because the table moves its current index after this signal.
        QMetaObject::invokeMethod(this, &SymbolPage::updateDetails, Qt::QueuedConnection);
    });
    if (m_section) {
        m_section->setCurrentIndex(0);
    }
}

void SymbolPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_startingCellSelected) {
        m_startingCellSelected = true;
        // Queued because the table has no cells until it has been laid out.
        QMetaObject::invokeMethod(this, &SymbolPage::selectStartingCell, Qt::QueuedConnection);
    }
}

void SymbolPage::selectStartingCell()
{
    // The table otherwise opens on U+0000. Done through the table because
    // setCurrentCodePoint() also switches away from the "All" section.
    const QAbstractItemModel *model = m_table ? m_table->model() : nullptr;
    if (!model) {
        return;
    }
    const int rows = std::min(model->rowCount(), StartingCellSearchRows);
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < model->columnCount(); ++column) {
            const QModelIndex index = model->index(row, column);
            if (model->data(index, Qt::DisplayRole).toString() == QLatin1String("!")) {
                m_table->setCurrentIndex(index);
                return;
            }
        }
    }
}

QString SymbolPage::currentName() const
{
    if (!m_table || !m_table->model()) {
        return {};
    }
    // KCharSelect has no public name lookup, but its tooltip is
    // "<glyph><br />NAME<br />code points...".
    static const QRegularExpression lineBreak(QStringLiteral("<br\\s*/?>"));
    const QString tooltip = m_table->model()->data(m_table->currentIndex(), Qt::ToolTipRole).toString();
    return QTextDocumentFragment::fromHtml(tooltip.section(lineBreak, 1, 1)).toPlainText().trimmed();
}

void SymbolPage::updateDetails()
{
    const char32_t codePoint = m_select->currentCodePoint();
    const QString name = currentName();
    m_name->setText(m_name->fontMetrics().elidedText(name.isEmpty() ? tr("Unknown name") : name, Qt::ElideRight, DetailsTextWidth));
    m_name->setToolTip(name);
    m_glyph->setText(QChar::isPrint(codePoint) ? QString::fromUcs4(&codePoint, 1) : QString());

    const auto category = static_cast<size_t>(QChar::category(codePoint));
    m_details->setText(category < std::size(CategoryNames) ? QString::fromLatin1(CategoryNames[category]) : QString());
}

void SymbolPage::onCellClicked()
{
    if (m_pickOnClick) {
        pickCurrent();
        return;
    }
    m_gridActive = true;
    m_table->setFocus();
}

bool SymbolPage::handleTableKey(QKeyEvent *key)
{
    const bool textEntry = !key->text().isEmpty() && key->text().at(0).isPrint() && !(key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    switch (key->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        pickCurrent();
        return true;
    default:
        break;
    }
    if (!m_search || (key->key() != Qt::Key_Backspace && !textEntry)) {
        return false;
    }
    // Typing returns to the search box, so the keystroke isn't lost.
    m_search->setFocus();
    QKeyEvent copy(key->type(), key->key(), key->modifiers(), key->text());
    QCoreApplication::sendEvent(m_search, &copy);
    return true;
}

void SymbolPage::reset()
{
    m_gridActive = false;
    if (m_search) {
        m_search->clear();
    }
    if (m_section) {
        m_section->setCurrentIndex(0);
    }
    selectStartingCell(); // Also returns the block filter to the top in "All".
}

void SymbolPage::focusSearch()
{
    if (m_search) {
        m_search->setFocus();
    }
}

void SymbolPage::pickCurrent()
{
    const char32_t codePoint = m_select->currentCodePoint();
    if (!QChar::isPrint(codePoint)) {
        return; // The table opens on U+0000; control characters shouldn't paste.
    }
    auto *data = new QMimeData;
    data->setText(QString::fromUcs4(&codePoint, 1));
    Q_EMIT picked(data);
}

bool SymbolPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_search && event->type() == QEvent::FocusIn) {
        m_gridActive = false;
    }
    if (m_table && watched == m_table->viewport() && event->type() == QEvent::MouseButtonPress) {
        // Decided at press time, because the press itself moves the current cell.
        const QPoint position = static_cast<QMouseEvent *>(event)->position().toPoint();
        m_pickOnClick = m_gridActive && m_table->indexAt(position) == m_table->currentIndex();
    }
    if (watched == m_table && event->type() == QEvent::KeyPress && handleTableKey(static_cast<QKeyEvent *>(event))) {
        return true;
    }
    if (watched == m_search && event->type() == QEvent::KeyPress && m_table) {
        auto *key = static_cast<QKeyEvent *>(event);
        switch (key->key()) {
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_Left:
        case Qt::Key_Right: {
            // Left and Right keep editing the search text once something is typed.
            if ((key->key() == Qt::Key_Left || key->key() == Qt::Key_Right) && !m_search->text().isEmpty()) {
                break;
            }
            QKeyEvent copy(key->type(), key->key(), key->modifiers());
            QCoreApplication::sendEvent(m_table, &copy);
            return true;
        }
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (m_search->text().isEmpty()) {
                pickCurrent();
                return true;
            }
            break; // Enter runs the search first when text is typed.
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}
