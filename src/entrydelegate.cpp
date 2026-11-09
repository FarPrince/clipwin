#include "entrydelegate.h"

#include <QPainter>
#include <QWidget>

namespace
{
constexpr qreal CornerRadius = 5;
constexpr qreal HoverFillAlpha = 0.25;
}

void paintEntryBackground(QPainter *painter, const QStyleOptionViewItem &option, const QRect &rect)
{
    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;
    if (!selected && !hovered) {
        return;
    }

    const QColor highlight = option.palette.color(QPalette::Active, QPalette::Highlight);
    QColor fill = highlight;
    if (!selected) {
        fill.setAlphaF(HoverFillAlpha);
    }
    const QColor outline = selected ? option.palette.color(QPalette::Active, QPalette::Base) : highlight;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setBrush(fill);
    painter->setPen(outline);
    painter->drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), CornerRadius, CornerRadius);
    painter->restore();
}

void EntryBackgroundDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &) const
{
    paintEntryBackground(painter, option, option.rect.adjusted(0, 1, 0, -1));
}

void EntryBackgroundDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &) const
{
    editor->setGeometry(option.rect);
}
