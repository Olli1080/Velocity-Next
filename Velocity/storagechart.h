#ifndef STORAGECHART_H
#define STORAGECHART_H

#include <QColor>
#include <QWidget>

class QPalette;

// Ring chart of used and free space on a drive or partition. Drawn at the
// widget's actual size and device pixel ratio, in colours taken from the
// palette, so it follows the window size, display scaling and dark mode.
class StorageChart : public QWidget
{
    Q_OBJECT

public:
    explicit StorageChart(QWidget *parent = nullptr);

    void setSpace(quint64 usedBytes, quint64 freeBytes);

    // Draw "Used Space" and "Free Space" with size and percentage next to the ring.
    void setLegendVisible(bool visible);

    static QColor usedColor(const QPalette &palette);
    static QColor freeColor(const QPalette &palette);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    double usedFraction() const;

    quint64 usedBytes = 0;
    quint64 freeBytes = 0;
    bool legendVisible = false;
};

#endif // STORAGECHART_H
