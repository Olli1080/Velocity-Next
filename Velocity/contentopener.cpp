#include "contentopener.h"

#include "archiveviewer.h"
#include "imagedialog.h"
#include "isodialog.h"
#include "packageviewer.h"
#include "qthelpers.h"
#include "strbdialog.h"
#include "svoddialog.h"
#include "textdialog.h"
#include "videoplayback.h"
#include "xdbfdialog.h"
#include "xexdialog.h"
#include "xmldialog.h"
#include "xuizdialog.h"
#include "ytgrdialog.h"

#include "package/TextDecoding.h"

#include <XboxInternals/Error.h>
#include <XboxInternals/AvatarAsset/AvatarAsset.h>
#include <XboxInternals/AvatarAsset/Ytgr.h>
#include <XboxInternals/Disc/Asf.h>
#include <XboxInternals/Disc/Svod.h>
#include <XboxInternals/Gpd/GpdBase.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Xex/Xex.h>
#include <XboxInternals/Xex/Xuiz.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QIODevice>
#include <QMessageBox>
#include <QProgressDialog>
#include <QStatusBar>
#include <QStorageInfo>
#include <QTemporaryDir>

#include <algorithm>
#include <string>
#include <vector>

using namespace XboxInternals;

using Type = Content::ContentType;

namespace ContentOpener
{

namespace
{

// Marks the windows OpenContent opened, for CloseViewers.
const char *const kViewerProperty = "contentOpenerViewer";

// Keeps an object alive as long as the QObject it is attached to. Children
// are deleted after the parent's own destructor has run, so a viewer's
// parser (which it deletes itself) is gone before the reader it used.
class Keeper : public QObject
{
public:
    Keeper(QObject *owner, std::shared_ptr<void> held) : QObject(owner), held(std::move(held)) { }

private:
    std::shared_ptr<void> held;
};

template <typename T>
void KeepWith(QObject *owner, std::unique_ptr<T> object)
{
    if (object)
        new Keeper(owner, std::shared_ptr<T>(std::move(object)));
}

void Present(QWidget *viewer, const Context &context)
{
    viewer->setAttribute(Qt::WA_DeleteOnClose);
    viewer->setProperty(kViewerProperty, true);
    if (context.show)
        context.show(viewer);
    else
        viewer->show();
}

// A local copy of a file in a directory of its own, under the file's name.
struct LocalCopy
{
    std::unique_ptr<QTemporaryDir> directory;   // null when the file was local already
    QString path;
};

QString SafeFileName(const QString &name)
{
    QString fileName = QFileInfo(name).fileName();
    // FATX and disc names may contain characters Windows refuses.
    for (QChar &c : fileName)
        if (QStringLiteral("<>:\"/\\|?*").contains(c) || c.unicode() < 0x20)
            c = QLatin1Char('_');
    return fileName.isEmpty() ? QStringLiteral("file") : fileName;
}

// Copies the source into a temporary directory. Returns an empty path if the
// user cancelled the copy.
LocalCopy CopyToTemp(Source &source, QWidget *parent)
{
    if (!source.localPath.isEmpty())
        return {nullptr, source.localPath};

    auto directory = std::make_unique<QTemporaryDir>(QDir::tempPath() + "/velocity-open-XXXXXX");
    if (!directory->isValid())
        throw XboxInternals::Error("Could not create a temporary directory.");
    const QString path = directory->filePath(SafeFileName(source.name));

    std::unique_ptr<BaseIO> io = source.openIO();
    const u64 total = source.size != 0 ? source.size : io->Length();

    QFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        throw XboxInternals::Error("Could not create a temporary copy of the file.");

    QProgressDialog progress(QObject::tr("Copying %1...").arg(source.name), QObject::tr("Cancel"),
            0, 1000, parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(500);

    std::vector<u8> buffer(1u << 20);
    io->SetPosition(0);
    for (u64 done = 0; done < total;)
    {
        const u32 chunk = static_cast<u32>(std::min<u64>(buffer.size(), total - done));
        io->ReadBytes(buffer.data(), chunk);
        if (out.write(reinterpret_cast<const char *>(buffer.data()), chunk) != chunk)
            throw XboxInternals::Error("Could not write the temporary copy of the file.");
        done += chunk;

        progress.setValue(static_cast<int>(done * 1000 / total));
        if (progress.wasCanceled())
            return {nullptr, QString()};
    }
    io->Close();
    out.close();

    return {std::move(directory), path};
}

QByteArray ReadAll(Source &source)
{
    if (!source.localPath.isEmpty())
    {
        QFile file(source.localPath);
        if (!file.open(QIODevice::ReadOnly))
            throw XboxInternals::Error("The file could not be read.");
        return file.readAll();
    }

    // SizeProblem has limited the size to 64 MiB.
    std::unique_ptr<BaseIO> io = source.openIO();
    QByteArray data(static_cast<qsizetype>(source.size), Qt::Uninitialized);
    io->SetPosition(0);
    io->ReadBytes(reinterpret_cast<u8 *>(data.data()), static_cast<u32>(data.size()));
    io->Close();
    return data;
}

void ShowStatus(const Context &context, const QString &message)
{
    if (context.statusBar != nullptr)
        context.statusBar->showMessage(message, 3000);
}

void OpenPackage(Type type, Source &source, const Context &context)
{
    const StfsPackageFlags flags = type == Type::Pec ? StfsPackageFlags::PEC : StfsPackageFlags{};

    if (!source.localPath.isEmpty())
    {
        auto package = std::make_unique<StfsPackage>(source.localPath.toStdString(), flags);
        Present(new PackageViewer(context.statusBar, package.release(), context.gpdActions,
                context.gameActions, context.parent), context);
        return;
    }

    if (source.openInPlace && source.readersEndWithCall)
    {
        std::unique_ptr<BaseIO> io = source.openIO();
        StfsPackage package(io.get(), flags);
        {
            PackageViewer viewer(context.statusBar, &package, context.gpdActions,
                    context.gameActions, context.parent, false);
            viewer.exec();
        }
        package.Close();
        return;
    }

    if (source.openInPlace)
    {
        auto package = std::make_unique<StfsPackage>(source.openIO().release(),
                flags | StfsPackageFlags::DeleteIO);
        Present(new PackageViewer(context.statusBar, package.release(), context.gpdActions,
                context.gameActions, context.parent), context);
        return;
    }

    // A package inside a package: edit a copy and put it back.
    LocalCopy copy = CopyToTemp(source, context.parent);
    if (copy.path.isEmpty())
        return;
    {
        StfsPackage package(copy.path.toStdString(), flags);
        {
            PackageViewer viewer(context.statusBar, &package, context.gpdActions,
                    context.gameActions, context.parent, false);
            viewer.exec();
        }
        package.Close();
    }
    if (source.writeBack)
        source.writeBack(copy.path);
}

void OpenXdbf(Source &source, const Context &context)
{
    if (!source.localPath.isEmpty())
    {
        auto gpd = std::make_unique<GpdBase>(source.localPath.toStdString());
        Present(new XdbfDialog(context.statusBar, std::move(gpd), nullptr, context.parent), context);
        return;
    }

    LocalCopy copy = CopyToTemp(source, context.parent);
    if (copy.path.isEmpty())
        return;

    auto gpd = std::make_unique<GpdBase>(copy.path.toStdString());
    ShowStatus(context, QObject::tr("Gpd parsed successfully"));

    bool changed = false;
    {
        XdbfDialog dialog(context.statusBar, std::move(gpd), &changed, context.parent);
        dialog.exec();
    }

    if (!changed)
        return;
    if (source.writeBack)
        source.writeBack(copy.path);
    else
        QMessageBox::information(context.parent, QObject::tr("Read-Only"),
                QObject::tr("The file is read-only here, so the changes were discarded."));
}

// XEX and XUIZ files are read while their viewer is open.
template <typename Parser, typename MakeDialog>
void OpenStreamed(Source &source, const Context &context, MakeDialog makeDialog)
{
    if (!source.localPath.isEmpty())
    {
        auto parser = std::make_unique<Parser>(source.localPath.toStdString());
        Present(makeDialog(std::move(parser)), context);
        return;
    }

    std::unique_ptr<BaseIO> io = source.openIO();
    auto parser = std::make_unique<Parser>(io.get());
    if (source.readersEndWithCall)
    {
        std::unique_ptr<QDialog> dialog(makeDialog(std::move(parser)));
        dialog->exec();
        return;
    }

    QDialog *dialog = makeDialog(std::move(parser));
    KeepWith(dialog, std::move(io));
    Present(dialog, context);
}

void OpenVideo(Source &source, const Context &context)
{
    if (!VideoPlayback::IsAvailable())
    {
        // Shows the "built without video support" message.
        VideoPlayback::Open(context.parent, source.name, source.name, nullptr);
        return;
    }

    {
        // DRM-protected ASF files would only fail inside the media backend
        // with an opaque format error.
        std::unique_ptr<BaseIO> probe = source.openIO();
        const bool drm = XboxInternals::Asf::IsDrmProtected(probe.get());
        probe->Close();
        if (drm)
            throw XboxInternals::Error("This video is DRM-protected (Windows Media DRM / PlayReady) "
                              "and cannot be played.");
    }

    if (source.openVideoStream)
    {
        if (std::unique_ptr<QIODevice> stream = source.openVideoStream())
        {
            VideoPlayback::Open(context.parent, std::move(stream), source.name, source.name);
            return;
        }
    }

    if (!source.localPath.isEmpty())
    {
        VideoPlayback::Open(context.parent, source.localPath, source.name, nullptr);
        return;
    }

    const QStorageInfo storage(QDir::tempPath());
    const QString problem = Content::VideoCopyProblem(source.size,
            storage.isValid() ? std::optional<u64>(storage.bytesAvailable()) : std::nullopt);
    if (!problem.isEmpty())
        throw XboxInternals::Error(problem.toStdString());

    LocalCopy copy = CopyToTemp(source, context.parent);
    if (copy.path.isEmpty())
    {
        ShowStatus(context, QObject::tr("Video copy cancelled"));
        return;
    }
    VideoPlayback::Open(context.parent, copy.path, source.name, std::move(copy.directory));
}

void OpenIso(Source &source, const Context &context)
{
    if (!source.localPath.isEmpty())
    {
        auto dialog = std::make_unique<IsoDialog>(context.statusBar, context.parent);
        if (!dialog->loadIsoContents(source.localPath))
            return;
        Present(dialog.release(), context);
        return;
    }

    // A disc image always opens over openIO(); it is too large to copy. Its
    // extraction reads on another thread, so where the opening window can
    // still change the file underneath (a package), the viewer is modal too.
    std::unique_ptr<BaseIO> io = source.openIO();
    if (source.readersEndWithCall || !source.openInPlace)
    {
        IsoDialog dialog(context.statusBar, context.parent);
        if (dialog.loadIsoContents(std::move(io), source.name))
            dialog.exec();
        return;
    }

    auto dialog = std::make_unique<IsoDialog>(context.statusBar, context.parent);
    if (!dialog->loadIsoContents(std::move(io), source.name))
        return;
    Present(dialog.release(), context);
}

void Open(Type type, Source &source, const Context &context)
{
    QWidget *const parent = context.parent;

    const QString sizeProblem = Content::SizeProblem(type, source.size);
    if (!sizeProblem.isEmpty())
        throw XboxInternals::Error(sizeProblem.toStdString());

    switch (type)
    {
        case Type::Stfs:
        case Type::Pec:
            OpenPackage(type, source, context);
            return;

        case Type::Svod:
        {
            if (!source.openSvod)
                throw XboxInternals::Error("GOD / SVOD content can only be opened from a device or "
                                  "from the local disk.");
            SVOD *svod = source.openSvod();
            if (source.readersEndWithCall)
            {
                SvodDialog dialog(svod, context.statusBar, parent);
                dialog.exec();
            }
            else
                Present(new SvodDialog(svod, context.statusBar, parent), context);
            return;
        }

        case Type::Xex:
            OpenStreamed<Xex>(source, context,
                    [parent](std::unique_ptr<Xex> xex) { return new XexDialog(std::move(xex), parent); });
            return;

        case Type::Xuiz:
            OpenStreamed<Xuiz>(source, context, [parent, &context](std::unique_ptr<Xuiz> xuiz)
                    { return new XuizDialog(context.statusBar, std::move(xuiz), parent); });
            return;

        case Type::Xdbf:
            OpenXdbf(source, context);
            return;

        case Type::Strb:
        case Type::Ytgr:
        case Type::Archive:
        {
            // These viewers read a local file, which stays until they close.
            LocalCopy copy = CopyToTemp(source, parent);
            if (copy.path.isEmpty())
                return;

            QWidget *viewer;
            if (type == Type::Strb)
                viewer = new StrbDialog(std::make_unique<AvatarAsset>(copy.path.toStdString()), parent);
            else if (type == Type::Ytgr)
                viewer = new YtgrDialog(std::make_unique<Ytgr>(copy.path.toStdString()), context.statusBar, parent);
            else
                viewer = new ArchiveViewer(copy.path, source.name, parent);

            KeepWith(viewer, std::move(copy.directory));
            Present(viewer, context);
            return;
        }

        case Type::Image:
        {
            const QByteArray data = ReadAll(source);
            QImage image;
            if (!image.loadFromData(data))
                throw XboxInternals::Error("The file is not a supported image.");
            Present(new ImageDialog(image, source.name, parent), context);
            return;
        }

        case Type::Text:
            Present(new TextDialog(ReadAll(source), source.name, parent), context);
            return;

        case Type::Xml:
            Present(new XmlDialog(PackageEditing::DecodeText(ReadAll(source)), source.name, parent),
                    context);
            return;

        case Type::Video:
            OpenVideo(source, context);
            return;

        case Type::Iso:
            OpenIso(source, context);
            return;

        case Type::Unknown:
            return;
    }
}

} // namespace

bool OpenContent(Type type, Source &source, const Context &context)
{
    if (type == Type::Unknown)
        return false;

    try
    {
        Open(type, source, context);
    }
    catch (const XboxInternals::Error &error)
    {
        QMessageBox::warning(context.parent, QObject::tr("Problem Opening"),
                QObject::tr("%1 could not be opened.\n\n%2")
                        .arg(source.name.isEmpty() ? QObject::tr("The file") : source.name,
                             QString::fromUtf8(error.what())));
    }
    catch (const std::exception &error)
    {
        QtHelpers::ShowUnexpectedError(context.parent, error);
    }
    return true;
}

void CloseViewers(QWidget *owner)
{
    const QList<QWidget *> children = owner->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
    for (QWidget *child : children)
        if (child->property(kViewerProperty).toBool())
            delete child;
}

} // namespace ContentOpener
