#pragma once

#include <QStyledItemDelegate>

/// The hover and selection box shared by clipboard entries and symbol cells.
/// Drawn here rather than by the widget style so that both have the same
/// corners at any size, and so a selected box has no accent-coloured outline.
void paintEntryBackground(QPainter *painter, const QStyleOptionViewItem &option, const QRect &rect);

/// Paints only the box; the content comes from an item widget on top.
class EntryBackgroundDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    /// The default offsets item widgets by the style's text margin, which
    /// leaves their content off-centre within the painted box.
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};
