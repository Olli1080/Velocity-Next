#ifndef CONTENTOPENER_H
#define CONTENTOPENER_H

#include "content/ContentType.h"

#include <XboxInternals/IO/BaseIO.h>

#include <QAction>
#include <QList>
#include <QString>

#include <functional>
#include <memory>

class QIODevice;
class QStatusBar;
class QWidget;
class SVOD;

// Opens a file in the viewer for its type, wherever the file lives: on a
// device, inside a package or disc image, or on the local disk. The device
// viewer, package viewer, disc image viewer and the main window's file drop
// all go through OpenContent, so every type opens the same way everywhere.
namespace ContentOpener
{

// Where a file's bytes come from. openIO is required; the rest is optional.
struct Source
{
    QString name;   // the file name, shown in window titles
    u64 size = 0;

    // A reader positioned anywhere in the file.
    std::function<std::unique_ptr<BaseIO>()> openIO;

    // Set when the file is on the local disk: viewers open it directly and
    // edits go straight to it.
    QString localPath;

    // Puts an edited local copy back in place of the file. Without it the
    // source is read-only and edits made in a viewer are discarded.
    std::function<void(const QString &editedCopy)> writeBack;

    // Opens packages and disc images over openIO() instead of over a
    // temporary copy, and package edits are written through that reader.
    // For readers that can write and grow the file (a FATX file), or for
    // read-only sources where a copy would only cost time.
    bool openInPlace = false;

    // The readers openIO() returns are only valid while OpenContent runs:
    // viewers that keep reading from the file are modal then. Otherwise they
    // are valid as long as the opening window lives.
    bool readersEndWithCall = false;

    // Streams a video without a temporary copy.
    std::function<std::unique_ptr<QIODevice>()> openVideoStream;

    // SVOD content is a header plus a data folder next to it, which only a
    // device or the local disk has.
    std::function<SVOD *()> openSvod;
};

struct Context
{
    QWidget *parent = nullptr;
    QStatusBar *statusBar = nullptr;
    QList<QAction *> gpdActions;
    QList<QAction *> gameActions;

    // Shows a non-modal viewer; the default calls show(). The main window
    // puts viewers into its MDI area instead.
    std::function<void(QWidget *viewer)> show;
};

// Opens the source as type. Problems are reported to the user. Returns false
// only for types there is no viewer for (Unknown).
bool OpenContent(Content::ContentType type, Source &source, const Context &context);

// Deletes the non-modal viewers OpenContent opened with owner as their
// parent. A package or disc image viewer calls it before releasing the
// package or image those viewers still read from.
void CloseViewers(QWidget *owner);

} // namespace ContentOpener

#endif // CONTENTOPENER_H
