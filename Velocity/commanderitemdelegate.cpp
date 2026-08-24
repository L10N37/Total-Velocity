#include "commanderitemdelegate.h"

#include <QApplication>
#include <QColor>
#include <QPainter>
#include <QPalette>
#include <QStyle>
#include <QWidget>

#include <utility>

CommanderItemDelegate::CommanderItemDelegate(MarkPredicate predicate, QObject *parent) :
    QStyledItemDelegate(parent), predicate(std::move(predicate))
{
}

void CommanderItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
        const QModelIndex &index) const
{
    if (!predicate || !predicate(index))
    {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    const bool dark = option.palette.color(QPalette::Base).lightness() < 128;
    QStyleOptionViewItem marked(option);
    initStyleOption(&marked, index);
    const QColor background = dark ? QColor(139, 38, 48) : QColor(255, 205, 205);
    const QColor foreground = dark ? QColor(255, 255, 255) : QColor(105, 0, 16);
    marked.state &= ~QStyle::State_Selected;
    marked.backgroundBrush = background;
    marked.palette.setColor(QPalette::Text, foreground);
    marked.palette.setColor(QPalette::WindowText, foreground);
    const QWidget *widget = marked.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &marked, painter, widget);
}
