// FATX write paths: a freshly formatted 1 MiB Content partition (16 KiB clusters, FAT16),
// then a stream of inject / create folder / create file / fill a folder with hundreds of empty
// files / remove / replace / write-in-place / reopen operations chosen by the input. The fill
// makes a directory outgrow its first cluster (256 entries). A model tracks what the partition
// must hold; after the
// last operation the drive is opened again and compared with it. Only operations the model says
// are valid (and that fit) are attempted, so an exception from one, or any difference from the
// model, is a finding.
#include "common.h"

#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/IO/MemoryIO.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace XboxInternals;

namespace
{
    constexpr u64 kContentAddress = 0x10000;
    constexpr u32 kSectorsPerCluster = 0x20;
    constexpr u64 kClusterSize = kSectorsPerCluster * FATX_SECTOR_SIZE;    // 16 KiB
    constexpr u64 kContentSize = 64 * kClusterSize;
    // Clusters the model may use: the root takes one, and a few stay spare.
    constexpr u64 kClusterBudget = 56;
    const char *const kSource = "mem:src";

    void Put16(std::vector<u8> &image, u64 offset, u16 value)
    {
        image[offset] = static_cast<u8>(value >> 8);
        image[offset + 1] = static_cast<u8>(value);
    }

    void Put32(std::vector<u8> &image, u64 offset, u32 value)
    {
        Put16(image, offset, static_cast<u16>(value >> 16));
        Put16(image, offset + 2, static_cast<u16>(value));
    }

    // The layout of tests/velocity/fatx_image.cpp: a newer dashboard's drive header with its
    // own partition table, and one formatted Content partition.
    std::vector<u8> FreshImage()
    {
        std::vector<u8> image(kContentAddress + kContentSize, 0);
        Put16(image, 0, 2);
        Put16(image, 2, 0);
        Put16(image, 4, 1525);
        Put16(image, 6, 1);
        Put32(image, 8, static_cast<u32>(kContentAddress / FAT_SECTOR_SIZE));
        Put32(image, 12, static_cast<u32>(kContentSize / FAT_SECTOR_SIZE));

        Put32(image, kContentAddress, FATX_MAGIC);
        Put32(image, kContentAddress + 4, 0x12345678);
        Put32(image, kContentAddress + 8, kSectorsPerCluster);
        Put32(image, kContentAddress + 12, 1);

        const u64 clusters = kContentSize / kClusterSize + 1;
        const u64 chainMapSize = (clusters * 2 + 0xFFF) & ~u64(0xFFF);
        const u64 chainMap = kContentAddress + FATX_HEADER_SIZE;
        Put16(image, chainMap, 0xFFF8);
        Put16(image, chainMap + 2, FAT_CLUSTER16_LAST);

        const u64 rootCluster = chainMap + chainMapSize;
        std::fill(image.begin() + static_cast<std::ptrdiff_t>(rootCluster),
                image.begin() + static_cast<std::ptrdiff_t>(rootCluster + kClusterSize), u8{0xFF});
        return image;
    }

    struct Input
    {
        const std::uint8_t *data;
        std::size_t size;
        std::size_t pos = 0;

        bool more() const { return pos < size; }
        u8 byte() { return pos < size ? data[pos++] : 0; }
        u16 word() { return static_cast<u16>(byte() << 8 | byte()); }
    };

    // A directory entry is 64 bytes, so a cluster holds this many; a directory with more
    // entries than that spills into further clusters.
    constexpr u64 kEntriesPerCluster = kClusterSize / 64;

    std::string ParentOf(const std::string &path)
    {
        const size_t slash = path.rfind('/');
        return slash == std::string::npos ? std::string() : path.substr(0, slash);
    }

    struct Model
    {
        std::set<std::string> folders;
        std::map<std::string, std::vector<u8>> files;
        // Slots used in each directory, deleted entries included: the drive does not compact
        // them, only a new entry with the name of a deleted one reuses its slot.
        std::map<std::string, u64> slots;
        std::map<std::string, std::set<std::string>> deletedNames;

        bool exists(const std::string &path) const { return folders.count(path) || files.count(path); }

        void addEntry(const std::string &path)
        {
            const std::string parent = ParentOf(path);
            if (deletedNames[parent].erase(path) == 0)
                slots[parent]++;
        }

        void removeEntry(const std::string &path)
        {
            deletedNames[ParentOf(path)].insert(path);
        }

        u64 slotsOf(const std::string &folder) const
        {
            const auto found = slots.find(folder);
            return found == slots.end() ? 0 : found->second;
        }

        // At least one cluster, and room for the end marker.
        static u64 DirectoryClusters(u64 slots)
        {
            return std::max<u64>(1, (slots + 1 + kEntriesPerCluster - 1) / kEntriesPerCluster);
        }

        u64 clusters() const
        {
            u64 used = DirectoryClusters(slotsOf("")) - 1;      // the root's first cluster is not counted
            for (const std::string &folder : folders)
                used += DirectoryClusters(slotsOf(folder));
            for (const auto &file : files)
                used += (file.second.size() + kClusterSize - 1) / kClusterSize;
            return used;
        }
    };

    std::string g_trace;

    void Trace(const std::string &line)
    {
        g_trace += line + "\n";
    }

    std::string List(const std::set<std::string> &items)
    {
        std::string out;
        for (const std::string &item : items)
            out += " [" + item + "]";
        return out;
    }

    [[noreturn]] void Fail(const std::string &what)
    {
        std::fprintf(stderr, "TRACE:\n%s", g_trace.c_str());
        std::fprintf(stderr, "MISMATCH: %s\n", what.c_str());
        std::fflush(stderr);

        std::abort();
    }

    std::string Join(const std::string &parent, const std::string &name)
    {
        return parent.empty() ? name : parent + "/" + name;
    }

    std::vector<std::string> Split(const std::string &path)
    {
        std::vector<std::string> parts;
        size_t start = 0;
        while (start <= path.size() && !path.empty())
        {
            const size_t slash = path.find('/', start);
            parts.push_back(path.substr(start, slash - start));
            if (slash == std::string::npos)
                break;
            start = slash + 1;
        }
        return parts;
    }

    std::vector<u8> Pattern(Input &in, u32 length)
    {
        std::vector<u8> data(length);
        u8 value = in.byte();
        const u8 step = static_cast<u8>(in.byte() | 1);
        for (u8 &b : data)
            b = (value += step);
        return data;
    }

    template <typename T>
    const T *Pick(Input &in, const std::vector<T> &items)
    {
        return items.empty() ? nullptr : &items[in.byte() % items.size()];
    }

    std::vector<std::string> Keys(const std::map<std::string, std::vector<u8>> &files)
    {
        std::vector<std::string> keys;
        for (const auto &file : files)
            keys.push_back(file.first);
        return keys;
    }

    std::string PickParent(Input &in, const Model &model)
    {
        std::vector<std::string> parents{""};
        for (const std::string &folder : model.folders)
            parents.push_back(folder);
        return *Pick(in, parents);
    }

    std::string FileName(Input &in)
    {
        static const std::vector<std::string> names{"a", "b", "c.bin", "dd", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee"};
        return *Pick(in, names);
    }

    std::string FolderName(Input &in)
    {
        static const std::vector<std::string> names{"f1", "f2", "f3"};
        return *Pick(in, names);
    }

    struct Drive
    {
        std::vector<u8> &image;
        std::unique_ptr<FatxDrive> drive;
        Partition *content = nullptr;

        explicit Drive(std::vector<u8> &image) : image(image) { open(); }

        void open()
        {
            drive.reset();
            drive = std::make_unique<FatxDrive>(std::make_unique<MemoryIO>(image.data(), image.size()),
                    FatxDriveType::HardDrive);
            content = nullptr;
            for (Partition *partition : drive->GetPartitions())
            {
                drive->GetFreeMemory(partition);
                if (partition->name == "Content")
                    content = partition;
            }
            if (content == nullptr)
                Fail("no Content partition");
        }

        FatxFileEntry *find(const std::string &path)
        {
            FatxFileEntry *entry = &content->root;
            for (const std::string &name : Split(path))
            {
                drive->GetChildFileEntries(entry);
                FatxFileEntry *next = nullptr;
                for (size_t i = 0; i < entry->cachedFiles.size(); i++)
                {
                    FatxFileEntry &child = entry->cachedFiles[i];
                    if (child.nameLen != FATX_ENTRY_DELETED && FatxDrive::NamesEqual(child.name, name))
                        next = &child;
                }
                if (next == nullptr)
                    Fail("cannot find " + path);
                entry = next;
            }
            return entry;
        }
    };

    void Collect(Drive &d, FatxFileEntry &folder, const std::string &path, std::set<std::string> &folders,
            std::map<std::string, FatxFileEntry *> &files)
    {
        d.drive->GetChildFileEntries(&folder);
        for (size_t i = 0; i < folder.cachedFiles.size(); i++)
        {
            FatxFileEntry &child = folder.cachedFiles[i];
            if (child.nameLen == FATX_ENTRY_DELETED)
                continue;
            const std::string childPath = Join(path, child.name);
            if (HasFlag(child.fileAttributes, FatxDirentAttributes::Directory))
            {
                folders.insert(childPath);
                Collect(d, child, childPath, folders, files);
            }
            else
            {
                files[childPath] = &child;
            }
        }
    }

    void Verify(Drive &d, const Model &model, const char *when)
    {
        std::set<std::string> folders;
        std::map<std::string, FatxFileEntry *> files;
        Collect(d, d.content->root, "", folders, files);
        if (folders != model.folders)
            Fail(std::string(when) + ": the folders differ: got" + List(folders) + ", expected" + List(model.folders));
        if (files.size() != model.files.size())
        {
            std::set<std::string> got, expected;
            for (const auto &file : files)
                got.insert(file.first);
            for (const auto &file : model.files)
                expected.insert(file.first);
            Fail(std::string(when) + ": the files differ: got" + List(got) + ", expected" + List(expected));
        }
        for (const auto &file : model.files)
        {
            auto found = files.find(file.first);
            if (found == files.end())
                Fail(std::string(when) + ": " + file.first + " is missing");
            if (found->second->fileSize != file.second.size())
                Fail(std::string(when) + ": the size of " + file.first + " differs");
            std::vector<u8> data(file.second.size());
            if (!data.empty())
            {
                FatxIO io = d.drive->GetFatxIO(found->second);
                io.SetPosition(0);
                io.ReadBytes(data.data(), static_cast<u32>(data.size()));
            }
            if (data != file.second)
                Fail(std::string(when) + ": the contents of " + file.first + " differ");
        }
    }

    u64 Clusters(size_t bytes)
    {
        return (bytes + kClusterSize - 1) / kClusterSize;
    }

    void Apply(Drive &d, Model &model, Input &in)
    {
        const u8 op = in.byte() % 8;
        switch (op)
        {
        case 0:     // inject from a file
        case 4:     // create an empty file
        {
            const std::string parent = PickParent(in, model);
            const std::string name = FileName(in);
            const std::vector<u8> data = op == 0 ? Pattern(in, in.word() % 0x9000) : std::vector<u8>();
            const std::string path = Join(parent, name);
            // one more cluster in case the entry makes the directory grow
            if (model.exists(path) || model.clusters() + Clusters(data.size()) + 1 > kClusterBudget)
                return;
            Trace((op == 0 ? "inject " : "create ") + path + " size " + std::to_string(data.size()));
            if (op == 0)
            {
                FuzzMemoryFiles()[kSource].assign(data.begin(), data.end());
                d.drive->InjectFile(d.find(parent), name, kSource);
            }
            else
            {
                d.drive->CreateFileX(d.find(parent), name);
            }
            model.files[path] = data;
            model.addEntry(path);
            return;
        }
        case 1:     // create folder, at most two deep
        {
            const std::string parent = PickParent(in, model);
            const std::string name = FolderName(in);
            const std::string path = Join(parent, name);
            if (model.exists(path) || parent.find('/') != std::string::npos ||
                    model.clusters() + 2 > kClusterBudget)
                return;
            Trace("folder " + path);
            d.drive->CreateFolder(d.find(parent), name);
            model.folders.insert(path);
            model.addEntry(path);
            return;
        }
        case 2:     // remove
        {
            const std::vector<std::string> keys = Keys(model.files);
            const std::string *path = Pick(in, keys);
            if (path == nullptr)
                return;
            const std::string target = *path;
            Trace("remove " + target);
            d.drive->RemoveFile(d.find(target));
            model.files.erase(target);
            model.removeEntry(target);
            return;
        }
        case 3:     // replace from a file
        {
            const std::vector<std::string> keys = Keys(model.files);
            const std::string *path = Pick(in, keys);
            const std::vector<u8> data = Pattern(in, in.word() % 0x9000);
            if (path == nullptr)
                return;
            if (model.clusters() - Clusters(model.files[*path].size()) + Clusters(data.size()) > kClusterBudget)
                return;
            FuzzMemoryFiles()[kSource].assign(data.begin(), data.end());
            Trace("replace " + *path + " size " + std::to_string(data.size()));
            FatxIO io = d.drive->GetFatxIO(d.find(*path));
            io.ReplaceFile(kSource);
            model.files[*path] = data;
            return;
        }
        case 5:     // write through FatxIO, possibly past the end
        {
            const std::vector<std::string> keys = Keys(model.files);
            const std::string *path = Pick(in, keys);
            const u16 at = in.word();
            const std::vector<u8> data = Pattern(in, in.word() % 0x6000);
            if (path == nullptr || data.empty())
                return;
            std::vector<u8> &file = model.files[*path];
            const size_t offset = file.empty() ? 0 : at % (file.size() + 1);
            const size_t newSize = std::max(file.size(), offset + data.size());
            if (model.clusters() - Clusters(file.size()) + Clusters(newSize) > kClusterBudget)
                return;
            Trace("write " + *path + " at " + std::to_string(offset) + " size " + std::to_string(data.size()));
            {
                FatxIO io = d.drive->GetFatxIO(d.find(*path));
                io.SetPosition(offset);
                io.WriteBytes(const_cast<u8 *>(data.data()), static_cast<u32>(data.size()));
                io.Flush();
            }
            file.resize(newSize);
            std::copy(data.begin(), data.end(), file.begin() + static_cast<std::ptrdiff_t>(offset));
            return;
        }
        case 6:     // close and open again
            Trace("reopen");
            d.open();
            Verify(d, model, "reopened");
            return;
        case 7:     // fill a folder with empty files, so its entries spill into further clusters
        {
            const std::string parent = PickParent(in, model);
            // Past 256 entries the directory needs a second cluster. Creating an entry reads the
            // whole directory again, so a fill is quadratic: keep it just above the limit.
            const u32 count = 250 + in.byte() % 60;
            Trace("fill " + (parent.empty() ? std::string("<root>") : parent) + " with " + std::to_string(count));
            FatxFileEntry *folder = d.find(parent);
            u32 made = 0;
            for (u32 i = 0; made < count; i++)
            {
                const std::string name = "n" + std::to_string(i);
                const std::string path = Join(parent, name);
                if (model.exists(path))
                    continue;
                const u64 savedSlots = model.slots[parent];
                const std::set<std::string> savedDeleted = model.deletedNames[parent];
                model.files[path];
                model.addEntry(path);
                if (model.clusters() + 1 > kClusterBudget)
                {
                    // does not fit: take it back
                    model.files.erase(path);
                    model.slots[parent] = savedSlots;
                    model.deletedNames[parent] = savedDeleted;
                    break;
                }
                d.drive->CreateFileX(folder, name);
                made++;
            }
            return;
        }
        }
    }

    const std::vector<u8> &Pristine()
    {
        static const std::vector<u8> image = FreshImage();
        return image;
    }
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    Input in{data, size};
    g_trace.clear();
    std::vector<u8> image = Pristine();
    Model model;

    try
    {
        Drive d(image);
        for (int ops = 0; ops < 24 && in.more(); ops++)
            Apply(d, model, in);
        d.open();
        Verify(d, model, "at the end");
    }
    catch (const std::exception &e)
    {
        Fail(std::string("a valid operation threw: ") + e.what());
    }
    return 0;
}
