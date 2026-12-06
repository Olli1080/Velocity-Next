// STFS write paths: a fresh package, then a stream of inject / create folder / remove / rename /
// replace / write-in-place / rehash / reopen operations chosen by the input. A model tracks
// what the package must hold; after the last operation the package is opened again and
// compared with it. Only operations the model says are valid are attempted, so an exception
// from one, or any difference from the model, is a finding.
#include "common.h"

#include <XboxInternals/IO/StfsIO.h>
#include <XboxInternals/Stfs/StfsPackage.h>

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
    const char *const kPackage = "mem:pkg";
    const char *const kSource = "mem:src";

    struct Input
    {
        const std::uint8_t *data;
        std::size_t size;
        std::size_t pos = 0;

        bool more() const { return pos < size; }
        u8 byte() { return pos < size ? data[pos++] : 0; }
        u16 word() { return static_cast<u16>(byte() << 8 | byte()); }
    };

    struct Model
    {
        std::set<std::string> folders;
        std::map<std::string, std::vector<u8>> files;

        bool exists(const std::string &path) const { return folders.count(path) || files.count(path); }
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
        return parent.empty() ? name : parent + "\\" + name;
    }

    std::string Parent(const std::string &path)
    {
        const size_t slash = path.rfind('\\');
        return slash == std::string::npos ? std::string() : path.substr(0, slash);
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
        static const std::vector<std::string> names{"a", "b", "c.bin", "dd", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee"};
        return *Pick(in, names);
    }

    std::string FolderName(Input &in)
    {
        static const std::vector<std::string> names{"f1", "f2", "f3"};
        return *Pick(in, names);
    }

    void Collect(const StfsFileListing &listing, const std::string &path, std::set<std::string> &folders,
            std::set<std::string> &files)
    {
        for (const StfsFileEntry &file : listing.fileEntries)
            files.insert(Join(path, file.name));
        for (const StfsFileListing &folder : listing.folderEntries)
        {
            const std::string folderPath = Join(path, folder.folder.name);
            folders.insert(folderPath);
            Collect(folder, folderPath, folders, files);
        }
    }

    std::vector<u8> ReadAll(StfsPackage &package, const std::string &path)
    {
        std::unique_ptr<StfsIO> io = package.GetStfsIO(path);
        std::vector<u8> data(static_cast<size_t>(io->Length()));
        io->SetPosition(0);
        if (!data.empty())
            io->ReadBytes(data.data(), static_cast<u32>(data.size()));
        return data;
    }

    void Verify(StfsPackage &package, const Model &model, const char *when)
    {
        std::set<std::string> folders, files;
        Collect(package.GetFileListing(), "", folders, files);
        if (folders != model.folders)
            Fail(std::string(when) + ": the folders differ: got" + List(folders) + ", expected" + List(model.folders));
        std::set<std::string> expected;
        for (const auto &file : model.files)
            expected.insert(file.first);
        if (files != expected)
            Fail(std::string(when) + ": the files differ: got" + List(files) + ", expected" + List(expected));
        for (const auto &file : model.files)
            if (ReadAll(package, file.first) != file.second)
                Fail(std::string(when) + ": the contents of " + file.first + " differ");
    }

    void Apply(std::unique_ptr<StfsPackage> &package, Model &model, Input &in)
    {
        const u8 op = in.byte() % 8;
        switch (op)
        {
        case 0:     // inject
        {
            const std::string path = Join(PickParent(in, model), FileName(in));
            const std::vector<u8> data = Pattern(in, in.word() % 0x5000);
            if (model.exists(path))
                return;
            Trace("inject " + path + " size " + std::to_string(data.size()));
            package->InjectData(const_cast<u8 *>(data.data()), static_cast<u32>(data.size()), path);
            model.files[path] = data;
            return;
        }
        case 1:     // create folder, at most two deep
        {
            const std::string parent = PickParent(in, model);
            const std::string path = Join(parent, FolderName(in));
            if (model.exists(path) || std::count(parent.begin(), parent.end(), '\\') > 0)
                return;
            Trace("folder " + path);
            package->CreateFolder(path);
            model.folders.insert(path);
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
            package->RemoveFile(target);
            model.files.erase(target);
            return;
        }
        case 3:     // rename
        {
            const std::vector<std::string> keys = Keys(model.files);
            const std::string *path = Pick(in, keys);
            const std::string name = FileName(in);
            if (path == nullptr)
                return;
            const std::string target = Join(Parent(*path), name);
            if (target == *path || model.exists(target))
                return;
            Trace("rename " + *path + " to " + name);
            package->RenameFile(name, *path);
            model.files[target] = model.files[*path];
            model.files.erase(*path);
            return;
        }
        case 4:     // replace from a file
        {
            const std::vector<std::string> keys = Keys(model.files);
            const std::string *path = Pick(in, keys);
            const std::vector<u8> data = Pattern(in, in.word() % 0x5000);
            if (path == nullptr)
                return;
            FuzzMemoryFiles()[kSource].assign(data.begin(), data.end());
            Trace("replace " + *path + " size " + std::to_string(data.size()));
            package->ReplaceFile(kSource, *path);
            model.files[*path] = data;
            return;
        }
        case 5:     // write through StfsIO, possibly past the end
        {
            const std::vector<std::string> keys = Keys(model.files);
            const std::string *path = Pick(in, keys);
            const u16 at = in.word();
            const std::vector<u8> data = Pattern(in, in.word() % 0x3000);
            if (path == nullptr)
                return;
            std::vector<u8> &file = model.files[*path];
            const size_t offset = file.empty() ? 0 : at % (file.size() + 1);
            Trace("write " + *path + " at " + std::to_string(offset) + " size " + std::to_string(data.size()));
            {
                std::unique_ptr<StfsIO> io = package->GetStfsIO(*path);
                io->SetPosition(offset);
                if (!data.empty())
                    io->WriteBytes(const_cast<u8 *>(data.data()), static_cast<u32>(data.size()));
                io->Flush();
            }
            if (offset + data.size() > file.size())
                file.resize(offset + data.size());
            std::copy(data.begin(), data.end(), file.begin() + static_cast<std::ptrdiff_t>(offset));
            return;
        }
        case 6:
            Trace("rehash");
            package->RebuildHashes();
            return;
        case 7:     // close and open again
            Trace("reopen");
            package.reset();
            package = std::make_unique<StfsPackage>(kPackage);
            Verify(*package, model, "reopened");
            return;
        }
    }
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    Input in{data, size};
    g_trace.clear();
    FuzzMemoryFiles()[kPackage].clear();
    Model model;

    StfsPackageFlags flags = StfsPackageFlags::Create;
    if (in.byte() & 1)
        flags = flags | StfsPackageFlags::Female;

    std::unique_ptr<StfsPackage> package;
    try
    {
        package = std::make_unique<StfsPackage>(kPackage, flags);
        for (int ops = 0; ops < 24 && in.more(); ops++)
            Apply(package, model, in);
        package.reset();
        package = std::make_unique<StfsPackage>(kPackage);
        Verify(*package, model, "at the end");
    }
    catch (const std::exception &e)
    {
        Fail(std::string("a valid operation threw: ") + e.what());
    }
    return 0;
}
