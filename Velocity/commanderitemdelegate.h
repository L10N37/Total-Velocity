#ifndef COMMANDERITEMDELEGATE_H
#define COMMANDERITEMDELEGATE_H

#include <QStyledItemDelegate>

#include <functional>

class CommanderItemDelegate : public QStyledItemDelegate
{
public:
    using MarkPredicate = std::function<bool(const QModelIndex&)>;

    explicit CommanderItemDelegate(MarkPredicate predicate, QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
            const QModelIndex &index) const override;

private:
    MarkPredicate predicate;
};

#endif // COMMANDERITEMDELEGATE_H
