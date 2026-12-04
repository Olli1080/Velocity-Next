#ifndef ARCHIVEVIEWER_H
#define ARCHIVEVIEWER_H

#include <QDialog>
#include <QSet>
#include <QString>
#include <QTableWidgetItem>

#include <functional>

struct archive;
struct archive_entry;

// Custom table item for numeric size sorting
class NumericSizeItem : public QTableWidgetItem
{
public:
    NumericSizeItem(const QString &text, qulonglong numericValue)
        : QTableWidgetItem(text), numericValue(numericValue) {}

    bool operator<(const QTableWidgetItem &other) const override
    {
        // Sort by numeric value stored in UserRole
        return data(Qt::UserRole).toULongLong() < other.data(Qt::UserRole).toULongLong();
    }

private:
    qulonglong numericValue;
};

namespace Ui {
class ArchiveViewer;
}

// Lists and extracts ZIP and 7z archives (plus RAR and tar, compressed with
// gzip, bzip2 or xz) through libarchive. Nothing is kept open between actions:
// every listing or extraction reads the archive file from the start.
class ArchiveViewer : public QDialog
{
    Q_OBJECT

public:
    explicit ArchiveViewer(const QString &archivePath, const QString &fileName, QWidget *parent = nullptr);
    ~ArchiveViewer();

private slots:
    void onExtractSelected();
    void onExtractAll();

private:
    Ui::ArchiveViewer *ui;
    QString archivePath;

    void loadArchiveContents();

    // Opens the archive and calls visit for every entry until it returns
    // false. Returns false (with a message in error) if the archive cannot be
    // read; a visitor that stops early is not an error.
    bool forEachEntry(const std::function<bool(archive *, archive_entry *)> &visit, QString &error) const;
};

#endif // ARCHIVEVIEWER_H
