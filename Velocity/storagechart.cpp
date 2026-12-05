#include "storagechart.h"

#include <XboxInternals/Stfs/StfsDefinitions.h>

#include <QEvent>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>

#include <algorithm>

using namespace XboxInternals;

namespace
{
    // Inner radius of the ring as a share of the outer radius.
    constexpr double kHoleRatio = 0.58;

    QString SizeText(quint64 bytes)
    {
        return QString::fromStdString(ByteSizeToString(bytes));
    }

    QString PercentText(double fraction)
    {
        return QString::number(fraction * 100.0, 'f', 1) + " %";
    }
}

StorageChart::StorageChart(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
}

void StorageChart::setSpace(quint64 used, quint64 free)
{
    usedBytes = used;
    freeBytes = free;

    const double fraction = usedFraction();
    if (usedBytes + freeBytes == 0)
        setToolTip(QString());
    else
        setToolTip(QString("Used Space: %1 (%2)\nFree Space: %3 (%4)")
                .arg(SizeText(usedBytes), PercentText(fraction), SizeText(freeBytes), PercentText(1.0 - fraction)));
    update();
}

void StorageChart::setLegendVisible(bool visible)
{
    legendVisible = visible;
    updateGeometry();
    update();
}

QColor StorageChart::usedColor(const QPalette &palette)
{
    return palette.color(QPalette::Highlight);
}

QColor StorageChart::freeColor(const QPalette &palette)
{
    return palette.color(QPalette::Mid);
}

QSize StorageChart::sizeHint() const
{
    return legendVisible ? QSize(360, 160) : QSize(64, 64);
}

QSize StorageChart::minimumSizeHint() const
{
    return legendVisible ? QSize(240, 96) : QSize(32, 32);
}

double StorageChart::usedFraction() const
{
    const quint64 total = usedBytes + freeBytes;
    return total == 0 ? 0.0 : static_cast<double>(usedBytes) / static_cast<double>(total);
}

void StorageChart::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange)
        update();
    QWidget::changeEvent(event);
}

void StorageChart::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF area = contentsRect();
    const QFontMetrics metrics(font());
    const qreal legendWidth = legendVisible ? std::min(area.width() * 0.55, 260.0) : 0.0;
    const qreal gap = legendVisible ? metrics.height() : 0.0;

    // The ring: a square on the left (or the whole widget without a legend).
    const qreal diameter = std::max<qreal>(0.0, std::min(area.width() - legendWidth - gap, area.height()) - 2.0);
    const QRectF outer(area.left() + 1.0, area.center().y() - diameter / 2.0, diameter, diameter);
    const qreal holeInset = diameter * (1.0 - kHoleRatio) / 2.0;
    const QRectF inner = outer.adjusted(holeInset, holeInset, -holeInset, -holeInset);

    QPainterPath hole;
    hole.addEllipse(inner);

    QPainterPath ring;
    ring.addEllipse(outer);
    ring = ring.subtracted(hole);

    painter.setPen(Qt::NoPen);
    painter.setBrush(freeColor(palette()));
    painter.drawPath(ring);

    const double fraction = usedFraction();
    if (fraction > 0.0)
    {
        // Used space clockwise from 12 o'clock.
        QPainterPath used;
        if (fraction >= 1.0)
            used.addEllipse(outer);
        else
        {
            used.moveTo(outer.center());
            used.arcTo(outer, 90.0, -360.0 * fraction);
            used.closeSubpath();
        }
        painter.setBrush(usedColor(palette()));
        painter.drawPath(used.subtracted(hole));
    }

    // The used percentage in the hole, when it fits.
    const QString percent = QString::number(qRound(fraction * 100.0)) + "%";
    if (usedBytes + freeBytes != 0 && inner.width() >= metrics.horizontalAdvance(percent) + 8 &&
            inner.height() >= metrics.height())
    {
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(inner, Qt::AlignCenter, percent);
    }

    if (!legendVisible)
        return;

    // Legend: a colour swatch, the name, then size and share on the next line.
    const qreal left = outer.right() + gap;
    const qreal swatch = metrics.height() * 0.8;
    const qreal lineHeight = metrics.height();
    const qreal entryHeight = lineHeight * 2.0;
    qreal top = area.center().y() - (entryHeight * 2.0 + lineHeight * 0.5) / 2.0;

    struct Entry
    {
        QString name;
        QColor color;
        quint64 bytes;
        double share;
    };
    const Entry entries[] = {
        {"Used Space", usedColor(palette()), usedBytes, fraction},
        {"Free Space", freeColor(palette()), freeBytes, 1.0 - fraction},
    };

    for (const Entry &entry : entries)
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(entry.color);
        painter.drawRoundedRect(QRectF(left, top + (lineHeight - swatch) / 2.0, swatch, swatch), 2.0, 2.0);

        const QRectF text(left + swatch + metrics.averageCharWidth(), top, area.right() - left - swatch, lineHeight);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, entry.name);
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(text.translated(0, lineHeight), Qt::AlignLeft | Qt::AlignVCenter,
                         SizeText(entry.bytes) + "  (" + PercentText(entry.share) + ")");

        top += entryHeight + lineHeight * 0.5;
    }
}
