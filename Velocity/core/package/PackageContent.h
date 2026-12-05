#ifndef VELOCITY_CORE_PACKAGE_PACKAGECONTENT_H
#define VELOCITY_CORE_PACKAGE_PACKAGECONTENT_H

#include <XboxInternals/Stfs/StfsPackage.h>

#include <string>
#include <vector>


namespace PackageEditing
{

// A file or folder of a package, with its path ("Folder\\file", no leading
// separator) so the view never has to rebuild it from the tree's labels.
struct PackageItem
{
    std::string path;
    std::string name;
    bool folder = false;
    u32 size = 0;
    u32 startingBlock = 0;
    u32 blocks = 0;
    StfsFileEntry entry;                    // as listed
    std::vector<PackageItem> children;      // folders only: folders first, then files
};

// The listing as a tree: the root's folders first, then its files.
std::vector<PackageItem> ReadTree(const StfsFileListing &listing);

std::string JoinPackagePath(const std::string &folder, const std::string &name);

// The last component of a package path.
std::string PackageFileName(const std::string &path);

// A file to extract and the folder below the destination it goes into ("" or
// "Folder/Sub/", with forward slashes as MultiProgressDialog expects).
struct ExtractItem
{
    StfsFileEntry entry;
    std::string folder;
};

// Every file of the package, in folders below the destination.
std::vector<ExtractItem> AllFiles(const StfsFileListing &listing);

// The selected files directly in the destination, the files of selected
// folders in folders named after them. A path that isn't in the listing is
// left out.
std::vector<ExtractItem> FilesToExtract(const StfsFileListing &listing, const std::vector<std::string> &paths);

// The title IDs of the "<title ID>.gpd" files in the package's root (a
// profile's game GPDs and its dashboard GPD).
std::vector<u32> GpdTitleIds(const StfsFileListing &listing);

} // namespace PackageEditing

#endif // VELOCITY_CORE_PACKAGE_PACKAGECONTENT_H
