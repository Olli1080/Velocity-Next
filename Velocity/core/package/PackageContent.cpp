#include "package/PackageContent.h"

#include <cctype>
#include <cstdlib>

namespace PackageEditing
{

namespace
{
    bool IsFolder(const StfsFileEntry &entry)
    {
        return (entry.flags & 2) != 0;
    }

    PackageItem Item(const StfsFileEntry &entry, const std::string &parent)
    {
        PackageItem item;
        item.path = JoinPackagePath(parent, entry.name);
        item.name = entry.name;
        item.folder = IsFolder(entry);
        item.size = entry.fileSize;
        item.startingBlock = entry.startingBlockNum;
        item.blocks = entry.blocksForFile;
        item.entry = entry;
        return item;
    }

    std::vector<PackageItem> Children(const StfsFileListing &listing, const std::string &path)
    {
        std::vector<PackageItem> items;
        for (const StfsFileListing &folder : listing.folderEntries)
        {
            PackageItem item = Item(folder.folder, path);
            item.folder = true;
            item.size = 0;
            item.children = Children(folder, item.path);
            items.push_back(std::move(item));
        }
        for (const StfsFileEntry &file : listing.fileEntries)
            items.push_back(Item(file, path));
        return items;
    }

    void CollectFiles(const StfsFileListing &listing, const std::string &folder, std::vector<ExtractItem> &out)
    {
        for (const StfsFileEntry &file : listing.fileEntries)
            out.push_back({file, folder});
        for (const StfsFileListing &sub : listing.folderEntries)
            CollectFiles(sub, folder + sub.folder.name + "/", out);
    }

    bool SameName(const std::string &a, const std::string &b)
    {
        return StfsPackage::MatchesFileName(a, b, false);
    }

    // The folder or file at `path`; exactly one of the two is set.
    void Find(const StfsFileListing &root, const std::string &path, const StfsFileListing **folder,
            const StfsFileEntry **file)
    {
        *folder = nullptr;
        *file = nullptr;

        std::vector<std::string> parts;
        size_t start = 0;
        while (start <= path.size())
        {
            size_t end = path.find('\\', start);
            if (end == std::string::npos)
                end = path.size();
            if (end > start)
                parts.push_back(path.substr(start, end - start));
            start = end + 1;
        }
        if (parts.empty())
            return;

        const StfsFileListing *current = &root;
        for (size_t i = 0; i < parts.size(); i++)
        {
            const bool last = i + 1 == parts.size();
            const StfsFileListing *next = nullptr;
            for (const StfsFileListing &sub : current->folderEntries)
                if (SameName(parts[i], sub.folder.name))
                    next = &sub;

            if (last)
            {
                if (next != nullptr)
                {
                    *folder = next;
                    return;
                }
                for (const StfsFileEntry &entry : current->fileEntries)
                    if (SameName(parts[i], entry.name))
                        *file = &entry;
                return;
            }
            if (next == nullptr)
                return;
            current = next;
        }
    }
}

std::vector<PackageItem> ReadTree(const StfsFileListing &listing)
{
    return Children(listing, "");
}

std::string JoinPackagePath(const std::string &folder, const std::string &name)
{
    if (folder.empty())
        return name;
    if (folder.back() == '\\')
        return folder + name;
    return folder + "\\" + name;
}

std::string PackageFileName(const std::string &path)
{
    const size_t separator = path.find_last_of('\\');
    return separator == std::string::npos ? path : path.substr(separator + 1);
}

std::vector<ExtractItem> AllFiles(const StfsFileListing &listing)
{
    std::vector<ExtractItem> items;
    CollectFiles(listing, "", items);
    return items;
}

std::vector<ExtractItem> FilesToExtract(const StfsFileListing &listing, const std::vector<std::string> &paths)
{
    std::vector<ExtractItem> items;
    for (const std::string &path : paths)
    {
        const StfsFileListing *folder = nullptr;
        const StfsFileEntry *file = nullptr;
        Find(listing, path, &folder, &file);

        if (file != nullptr)
            items.push_back({*file, ""});
        else if (folder != nullptr)
            CollectFiles(*folder, folder->folder.name + "/", items);
    }
    return items;
}

std::vector<u32> GpdTitleIds(const StfsFileListing &listing)
{
    std::vector<u32> ids;
    for (const StfsFileEntry &file : listing.fileEntries)
    {
        const std::string &name = file.name;
        const size_t dot = name.find('.');
        if (dot == std::string::npos || dot == 0 || dot > 8)
            continue;

        std::string extension = name.substr(dot);
        for (char &c : extension)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (extension != ".gpd")
            continue;

        bool hex = true;
        for (size_t i = 0; i < dot; i++)
            hex = hex && std::isxdigit(static_cast<unsigned char>(name[i]));
        if (hex)
            ids.push_back(static_cast<u32>(std::strtoul(name.substr(0, dot).c_str(), nullptr, 16)));
    }
    return ids;
}

} // namespace PackageEditing
