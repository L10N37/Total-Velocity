#include "dragdroptreewidget.h"
#include <QMimeData>

DragDropTreeWidget::DragDropTreeWidget(QWidget *parent) :
    QTreeWidget(parent)
{
    setAcceptDrops(true);
}

QMimeData *DragDropTreeWidget::mimeData(const QList<QTreeWidgetItem*> &items) const
{
    QMimeData *data = QTreeWidget::mimeData(items);
    data->setData("application/x-velocity-fatx", QByteArray("selected-fatx-entries"));
    return data;
}

void DragDropTreeWidget::dragEnterEvent(QDragEnterEvent *event)
{
    emit dragEntered(event);
}

void DragDropTreeWidget::dragMoveEvent(QDragMoveEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void DragDropTreeWidget::dropEvent(QDropEvent *event)
{
    if (event->mimeData()->hasUrls())
        emit dragDropped(event);
    else
        event->ignore();
}

void DragDropTreeWidget::dragLeaveEvent(QDragLeaveEvent *event)
{
    emit dragLeft(event);
}
