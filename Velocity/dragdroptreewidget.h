#ifndef DRAGDROPLISTWIDGET_H
#define DRAGDROPLISTWIDGET_H

#include <QTreeWidget>
#include <QDragEnterEvent>

class DragDropTreeWidget : public QTreeWidget
{
    Q_OBJECT
public:
    explicit DragDropTreeWidget(QWidget *parent = nullptr);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;

signals:
    void dragDropped(QDropEvent *event);
    void dragEntered(QDragEnterEvent *event);
    void dragLeft(QDragLeaveEvent *event);
};

#endif // DRAGDROPLISTWIDGET_H


