// Writes seed inputs through the real XboxInternals API:
//   SEED_OUT=<dir> fuzz_seedgen  ->  <dir>/fatx/*.img, <dir>/gpd/*.gpd, <dir>/stfs/*.pkg
#include "fatx_image.h"

#include <XboxInternals/Gpd/AvatarAwardGpd.h>
#include <XboxInternals/Gpd/DashboardGpd.h>
#include <XboxInternals/Gpd/GameGpd.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Utils.h>

#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace XboxInternals;
namespace fs = std::filesystem;

namespace
{
    void Put16(std::vector<u8> &out, u16 v) { out.push_back(u8(v >> 8)); out.push_back(u8(v)); }
    void Put32(std::vector<u8> &out, u32 v) { Put16(out, u16(v >> 16)); Put16(out, u16(v)); }
    void Put64(std::vector<u8> &out, u64 v) { Put32(out, u32(v >> 32)); Put32(out, u32(v)); }
    void PutEntry(std::vector<u8> &out, EntryType type, u64 id, u32 specifier, u32 length)
    {
        Put16(out, static_cast<u16>(type));
        Put64(out, id);
        Put32(out, specifier);
        Put32(out, length);
    }

    // Same as tests/velocity/gpd_fixture.cpp WriteEmptyGpd.
    void WriteEmptyGpd(const fs::path &path)
    {
        constexpr u32 kEntryTableLength = 256, kFreeMemTableLength = 128, kSyncDataSize = 0x18;
        struct Group { EntryType type; u64 syncListId; u64 syncDataId; };
        const Group groups[] = {
            { EntryType::Achievement, 0x100000000, 0x200000000 },
            { EntryType::Setting, 0x100000000, 0x200000000 },
            { EntryType::Title, 0x100000000, 0x200000000 },
            { EntryType::AvatarAward, 1, 2 },
        };
        std::vector<u8> file;
        Put32(file, 0x58444246);
        Put32(file, 0x10000);
        Put32(file, kEntryTableLength);
        Put32(file, static_cast<u32>(std::size(groups)) * 2);
        Put32(file, kFreeMemTableLength);
        Put32(file, 1);
        std::vector<u8> data;
        for (const Group &group : groups)
        {
            const u32 specifier = static_cast<u32>(data.size());
            PutEntry(file, group.type, group.syncListId, specifier + kSyncDataSize, 0);
            PutEntry(file, group.type, group.syncDataId, specifier, kSyncDataSize);
            Put64(data, 1);
            Put64(data, 0);
            Put64(data, 0);
        }
        file.resize(0x18 + kEntryTableLength * 0x12, 0);
        const u32 end = static_cast<u32>(data.size());
        Put32(file, end);
        Put32(file, 0xFFFFFFFF - end);
        file.resize(0x18 + kEntryTableLength * 0x12 + kFreeMemTableLength * 8, 0);
        file.insert(file.end(), data.begin(), data.end());
        std::ofstream(path, std::ios::binary | std::ios::trunc)
                .write(reinterpret_cast<const char *>(file.data()), static_cast<std::streamsize>(file.size()));
    }

    void Gpds(const fs::path &dir)
    {
        fs::create_directories(dir);
        WriteEmptyGpd(dir / "empty.gpd");

        WriteEmptyGpd(dir / "game.gpd");
        {
            GameGpd gpd(Utils::PathToUtf8(dir / "game.gpd"));
            gpd.StartWriting();
            std::vector<u8> png = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 0 };
            for (u32 i = 0; i < 3; ++i)
            {
                AchievementEntry entry{};
                entry.achievementID = i + 1;
                entry.imageID = i + 1;
                entry.gamerscore = 10 * (i + 1);
                entry.flags = i == 0 ? AchievementFlags::Unlocked | AchievementFlags::UnlockedMarker : AchievementFlags{};
                entry.name = L"Achievement " + std::to_wstring(i);
                entry.lockedDescription = L"locked";
                entry.unlockedDescription = L"unlocked";
                gpd.CreateAchievement(&entry, png.data(), static_cast<u32>(png.size()));
            }
            SettingEntry title{};
            title.type = SettingEntryType::UnicodeString;
            title.str = L"Test Game";
            gpd.CreateSettingEntry(&title, 0x1234);
            SettingEntry blob{};
            blob.type = SettingEntryType::Binary;
            blob.binaryData = { 1, 2, 3, 4, 5 };
            gpd.CreateSettingEntry(&blob, 0x1235);
            gpd.StopWriting();
        }

        WriteEmptyGpd(dir / "dashboard.gpd");
        {
            DashboardGpd gpd(Utils::PathToUtf8(dir / "dashboard.gpd"));
            for (u32 i = 0; i < 2; ++i)
            {
                TitleEntry entry{};
                entry.titleID = 0x41560800 + i;
                entry.achievementCount = 3;
                entry.totalGamerscore = 60;
                entry.gameName = L"Game " + std::to_wstring(i);
                gpd.CreateTitleEntry(&entry);
            }
            SettingEntry gamerscore{};
            gamerscore.type = SettingEntryType::Int32;
            gamerscore.int32 = 10;
            gpd.CreateSettingEntry(&gamerscore, 0x10040006);
        }

        WriteEmptyGpd(dir / "award.gpd");
        {
            AvatarAwardGpd gpd(Utils::PathToUtf8(dir / "award.gpd"));
            AvatarAwardData award{};
            award.name = L"Shirt";
            award.unlockedDescription = L"got it";
            award.lockedDescription = L"not yet";
            gpd.CreateAvatarAward(&award);
        }
    }

    // Packages with a folder and files of several sizes, so the file table, the block chains and
    // the second level of hash tables (more than 170 blocks) are there to be mutated. The
    // header-only packages of tests/make_test_pkg.py cover the metadata.
    void Stfs(const fs::path &dir)
    {
        fs::create_directories(dir);
        const struct { const char *name; StfsPackageFlags flags; } packages[] = {
            { "plain.pkg", StfsPackageFlags::Create },
            { "female.pkg", StfsPackageFlags::Create | StfsPackageFlags::Female },
        };
        for (const auto &spec : packages)
        {
            const fs::path path = dir / spec.name;
            fs::remove(path);
            {
                StfsPackage package(Utils::PathToUtf8(path), spec.flags);
                package.CreateFolder("folder");
                std::vector<u8> small(100, 0x11);
                std::vector<u8> blocks(0x3000, 0x22);
                std::vector<u8> large(0xB0000 + 17, 0x33);      // 177 blocks: past one hash table
                package.InjectData(small.data(), static_cast<u32>(small.size()), "small.bin");
                package.InjectData(blocks.data(), static_cast<u32>(blocks.size()), "folder\\blocks.bin");
                package.InjectData(large.data(), static_cast<u32>(large.size()), "large.bin");
                package.RemoveFile("small.bin");
                package.RebuildHashes();
            }
        }
    }

    void Fatx(const fs::path &dir)
    {
        fs::create_directories(dir);
        VelocityTest::FatxImage image(16 * 16 * 1024);
        FatxFileEntry *content = image.folder(image.contentRoot(), "Content");
        FatxFileEntry *user = image.folder(*content, "0000000000000000");
        image.addFile(*user, "small.bin", std::vector<u8>(100, 0x11));
        image.addFile(*user, "two-clusters.bin", std::vector<u8>(20000, 0x22));
        image.addFile(image.contentRoot(), "name.txt", { 'h', 'i' });
        image.reopen();
        fs::copy_file(image.path(), dir / "drive.img", fs::copy_options::overwrite_existing);
    }
}

// Built as a libFuzzer target so it links against the instrumented library: the work happens in
// LLVMFuzzerInitialize, which exits. Output directory: environment variable SEED_OUT.
extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    const char *out = std::getenv("SEED_OUT");
    if (out == nullptr)
        std::exit(1);
    try
    {
        Gpds(fs::path(out) / "gpd");
        Fatx(fs::path(out) / "fatx");
        Stfs(fs::path(out) / "stfs");
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "seedgen: %s\n", e.what());
        std::exit(1);
    }
    std::exit(0);
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *, std::size_t)
{
    return 0;
}
