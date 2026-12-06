// STFS packages built in memory: header validation, block chains, resizing,
// counters, rehash/resign and the file listing.

#include <XboxInternals/Error.h>
#include <XboxInternals/Utils.h>
#include <XboxInternals/IO/MemoryIO.h>
#include <XboxInternals/IO/StfsIO.h>
#include <XboxInternals/Stfs/StfsDefinitions.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Stfs/XContentHeader.h>

#include "test_helpers.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace XboxInternals;

using namespace XbiTest;

TEST(Stfs, NameMatchingAndGeometry)
{
    // Kernel StfsLookupElementNameInDirectory uses IoIsNameInExpression
    // with ignore-case: '*' and '?' patterns, case-insensitive.
    CHECK(StfsPackage::MatchesFileName("SAVEGAME.BIN", "savegame.bin"),
          "STFS name match is case-insensitive");
    CHECK(StfsPackage::MatchesFileName("*.bin", "SaveGame.BIN"),
          "STFS name match supports '*'");
    CHECK(StfsPackage::MatchesFileName("s?ve*", "savegame.bin"),
          "STFS name match supports '?'");
    CHECK(!StfsPackage::MatchesFileName("save", "savegame.bin"),
          "STFS name match requires the whole name");
    CHECK(!StfsPackage::MatchesFileName("a?c", "ac"),
          "STFS '?' requires one character");
    CHECK(StfsPackage::MatchesFileName("*", ""), "STFS '*' matches empty");
    CHECK(StfsPackage::MatchesFileName("a*b", "a*b", false),
          "STFS exact match keeps wildcard characters literal");
    CHECK(!StfsPackage::MatchesFileName("a*", "abc", false),
          "STFS exact match does not treat '*' as a pattern");
    CHECK(StfsPackage::MatchesFileName("SAVE.BIN", "save.bin", false),
          "STFS exact match is still case-insensitive");

    // Kernel StfsComputeNumberOfDataBlocks (male geometry, 0x800DFA40).
    struct Case { u64 blocks; u32 expected; };
    const Case cases[] = {
        {0x0, 0x0}, {0xAA, 0xA8}, {0xAC, 0xAA}, {0x723A, 0x70E4},
        {0xE000, 0xDD5E}, {0x4AF767, 0x4A16EF}, {0x4AF768, 0x4A16F0},
        {0x4BDA85, 0x4AF768}, {0x100000, 0xFD016},
    };
    for (const auto &c : cases)
    {
        CHECK(StfsPackage::ComputeNumberOfDataBlocks(c.blocks) == c.expected,
              "STFS data-block geometry matches the kernel formula");
    }

    CHECK(StfsPackage::ComputeAllocatedBlocksForSize(0x1000ull * 0xAC) == 0xAA,
          "STFS size helper rounds up to 4 KiB blocks");
}

TEST(Stfs, CorruptHeaders)
{
    const std::size_t size = 0xC000;

    // 1. Invalid file-system value: must be rejected before any enum cast.
    {
        std::vector<u8> header(size, 0);
        header[0] = 'L'; header[1] = 'I'; header[2] = 'V'; header[3] = 'E';
        putBE32(header, 0x340, static_cast<std::uint32_t>(size));  // headerSize
        putBE32(header, 0x3A9, 0x12345678);                       // fileSystem
        MemoryIO io(header.data(), header.size());
        CHECK(throws([&] { XContentHeader metadata(&io); }),
              "invalid STFS file system is rejected");
    }

    // 2. Avatar metadata with an invalid installer type.
    {
        std::vector<u8> header(size, 0);
        header[0] = 'L'; header[1] = 'I'; header[2] = 'V'; header[3] = 'E';
        putBE32(header, 0x340, static_cast<std::uint32_t>(size));
        putBE32(header, 0x344, 0x9000);                 // AvatarItem
        putBE32(header, 0x3A9, 0);                      // FileSystemSTFS
        putBE32(header, 0x3D9, 0xA5A5A5A5);             // subCategory
        header[0x3F1] = 0x00;                           // skeleton 0 (valid)
        putBE32(header, 0x971A, 0x7F7F7F7F);            // installerType
        MemoryIO io(header.data(), header.size());
        CHECK(throws([&] { XContentHeader metadata(&io); }),
              "invalid STFS installer type is rejected");
    }

    // 3. Valid installer type with a garbage resume state and thumbnail sizes.
    {
        std::vector<u8> header(size, 0);
        header[0] = 'L'; header[1] = 'I'; header[2] = 'V'; header[3] = 'E';
        putBE32(header, 0x340, static_cast<std::uint32_t>(size));
        putBE32(header, 0x344, 0x9000);                 // AvatarItem
        putBE32(header, 0x3A9, 0);                      // FileSystemSTFS
        putBE32(header, 0x3D9, 0xA5A5A5A5);             // subCategory
        header[0x3F1] = 0x00;                           // skeleton 0 (valid)
        putBE32(header, 0x971A, 0x50245443);            // TitleContentProgressCache
        putBE32(header, 0x971E, 0xDEADBEEF);            // resumeState
        MemoryIO io(header.data(), header.size());
        bool failed = false;
        try
        {
            XContentHeader metadata(&io);
        }
        catch (const XboxInternals::Error &e)
        {
            std::fprintf(stderr, "  (corrupt STFS parse threw: %s)\n", e.what());
            failed = true;
        }
        catch (const std::exception &e)
        {
            std::fprintf(stderr, "  (corrupt STFS parse threw: %s)\n", e.what());
            failed = true;
        }
        catch (...)
        {
            failed = true;
        }
        CHECK(!failed, "corrupt STFS metadata parses without UB");
    }

    // 4. Invalid skeleton version is rejected.
    {
        std::vector<u8> header(size, 0);
        header[0] = 'L'; header[1] = 'I'; header[2] = 'V'; header[3] = 'E';
        putBE32(header, 0x340, static_cast<std::uint32_t>(size));
        putBE32(header, 0x344, 0x9000);                 // AvatarItem
        putBE32(header, 0x3A9, 0);                      // FileSystemSTFS
        putBE32(header, 0x3D9, 0xA5A5A5A5);             // subCategory
        header[0x3F1] = 0x7F;                           // invalid skeleton
        MemoryIO io(header.data(), header.size());
        CHECK(throws([&] { XContentHeader metadata(&io); }),
              "invalid STFS skeleton version is rejected");
    }
}

TEST(Stfs, ResignFailureLeavesPackageIntact)
{
    // A CON package with a valid console type, plus an all-zero keyvault
    // (right size, no usable RSA key). The resign must fail without writing
    // anything: a failed resign used to poison the in-memory certificate,
    // which a later rehash then wrote to disk, leaving the package
    // unreadable ("Invalid console type").
    const std::size_t size = 0xC000;

    std::vector<u8> package(size, 0);
    package[0] = 'C'; package[1] = 'O'; package[2] = 'N'; package[3] = ' ';
    putBE32(package, 0x4 + 0x18, 1);                          // console type: DevKit
    putBE32(package, 0x340, static_cast<std::uint32_t>(size)); // headerSize
    putBE32(package, 0x344, 1);                               // contentType: SavedGame
    putBE32(package, 0x3A9, 0);                               // fileSystem: STFS

    MemoryIO io(package.data(), package.size());

    std::unique_ptr<XContentHeader> metadata;
    try
    {
        metadata = std::make_unique<XContentHeader>(&io);
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (synthetic CON parse threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (synthetic CON parse threw: %s)\n", e.what());
    }

    CHECK(metadata != nullptr, "synthetic CON header parses");
    if (!metadata)
        return;

    const std::vector<u8> before = package;

    std::vector<u8> kv(0x4000, 0);
    CHECK(throws([&] { metadata->ResignHeader(kv.data(), kv.size()); }),
          "resign with a zero keyvault throws");

    std::vector<u8> kvTrimmed(0x3FF0, 0);
    CHECK(throws([&] { metadata->ResignHeader(kvTrimmed.data(), kvTrimmed.size()); }),
          "resign with a zero 0x3FF0 keyvault throws");

    std::vector<u8> kvExtended(0x4010, 0);
    CHECK(throws([&] { metadata->ResignHeader(kvExtended.data(), kvExtended.size()); }),
          "resign with an unsupported 0x4010 keyvault throws");

    bool unchanged = (package == before);
    if (!unchanged)
    {
        std::size_t first = 0;
        while (first < package.size() && package[first] == before[first])
            ++first;
        std::fprintf(stderr, "  (first byte changed at 0x%zX)\n", first);
    }
    CHECK(unchanged, "failed resign leaves the package byte-for-byte intact");

    // A later rehash writes the metadata back; it must not resurrect the
    // rejected keyvault's certificate either.
    metadata->WriteMetaData();
    CHECK(std::equal(package.begin() + 0x4, package.begin() + 0x22C,
                     before.begin() + 0x4),
          "rehash after a failed resign keeps the original certificate");
}

// STFS chains end at 0xFFFFFF. When a 0x7FFFFF terminator was compared
// instead, every chain gained a bogus trailing block and StfsIO threw on
// any read that reached EOF.
TEST(Stfs, BlockChainTerminator)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("stfs_chain.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    std::vector<u8> data(0x2345);
    for (std::size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<u8>(i * 7 + 3);

    bool completed = false;
    try
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        package.InjectData(data.data(), static_cast<u32>(data.size()), "data.bin");
        package.InjectData(data.data(), 0, "empty.bin");

        StfsFileEntry entry = package.GetFileEntry("data.bin");
        package.GenerateBlockChain(&entry, true);
        CHECK(entry.blocksForFile == 3, "STFS 0x2345-byte file uses 3 blocks");
        CHECK(entry.blockChain.size() == entry.blocksForFile,
              "STFS block chain stops at the terminator");
        CHECK(std::find(entry.blockChain.begin(), entry.blockChain.end(),
                        kBlockChainTerminator) == entry.blockChain.end(),
              "STFS block chain excludes the terminator");

        std::unique_ptr<StfsIO> io(package.GetStfsIO("data.bin"));
        std::vector<u8> readBack(static_cast<std::size_t>(io->Length()));
        io->ReadBytes(readBack.data(), static_cast<u32>(readBack.size()));
        CHECK(readBack == data, "StfsIO reads a file to EOF");
        io.reset();

        // Appending at a block-aligned EOF must allocate a new block, not
        // overwrite the start of the last existing block.
        std::vector<u8> aligned(0x1000, 0x5A);
        package.InjectData(aligned.data(), static_cast<u32>(aligned.size()), "aligned.bin");
        std::unique_ptr<StfsIO> alignedIO(package.GetStfsIO("aligned.bin"));
        alignedIO->SetPosition(0x1000);
        u8 extra = 0xA5;
        alignedIO->WriteBytes(&extra, 1);
        CHECK(alignedIO->GetPosition() == 0x1001,
              "StfsIO append advances one byte");

        std::vector<u8> appended(0x1001);
        alignedIO->SetPosition(0);
        alignedIO->ReadBytes(appended.data(), static_cast<u32>(appended.size()));
        CHECK(std::equal(aligned.begin(), aligned.end(), appended.begin()),
              "StfsIO block-aligned append preserves the last block");
        CHECK(appended.back() == extra, "StfsIO block-aligned append writes the new byte");

        // Growing a 1-byte file by 0x1001 bytes needs exactly two blocks;
        // a size-delta split over-allocated a third one.
        const u8 seed = 0x11;
        package.InjectData(const_cast<u8*>(&seed), 1, "grow.bin");
        std::unique_ptr<StfsIO> growIO(package.GetStfsIO("grow.bin"));
        std::vector<u8> grown(0x1001, 0x77);
        growIO->SetPosition(0);
        growIO->WriteBytes(grown.data(), static_cast<u32>(grown.size()));
        CHECK(growIO->Length() == 0x1001, "StfsIO growth sets the new size");
        growIO.reset();

        // StfsIO writes the entry straight to disk; StfsPackage's cached
        // listing is not updated, so verify through a fresh package.
        StfsPackage reopened(Utils::PathToUtf8(path));
        StfsFileEntry grownEntry = reopened.GetFileEntry("grow.bin");
        CHECK(grownEntry.fileSize == 0x1001, "StfsIO growth persists the file size");
        CHECK(grownEntry.blocksForFile == 2, "StfsIO growth allocates ceil(size/0x1000) blocks");
        reopened.GenerateBlockChain(&grownEntry, true);
        CHECK(grownEntry.blockChain.size() == 2, "StfsIO growth chain matches the block count");

        std::unique_ptr<StfsIO> grownIO(reopened.GetStfsIO("grow.bin"));
        std::vector<u8> grownBack(0x1001);
        grownIO->ReadBytes(grownBack.data(), static_cast<u32>(grownBack.size()));
        CHECK(grownBack == grown, "StfsIO growth preserves the written data");
        grownIO.reset();
        alignedIO.reset();

        StfsFileEntry empty = package.GetFileEntry("empty.bin");
        CHECK(empty.startingBlockNum == kBlockChainTerminator,
              "empty STFS file starts at the terminator");
        package.GenerateBlockChain(&empty, true);
        CHECK(empty.blockChain.empty(), "empty STFS file has no blocks");
        CHECK(!throws([&] { std::unique_ptr<StfsIO> emptyIO(package.GetStfsIO("empty.bin")); }),
              "StfsIO opens an empty file");

        // A zero-byte entry has no start block to validate.
        const fs::path emptyOut = TempPath("empty.out");
        package.ExtractFile("empty.bin", Utils::PathToUtf8(emptyOut));
        CHECK(fs::exists(emptyOut) && fs::file_size(emptyOut) == 0,
              "STFS extracts a zero-byte file");
        fs::remove(emptyOut, ignored);

        const fs::path replPath = TempPath("repl.bin");
        {
            std::ofstream src(replPath, std::ios::binary | std::ios::trunc);
            std::vector<u8> payload(0x1234, 0x5A);
            src.write(reinterpret_cast<const char *>(payload.data()),
                    static_cast<std::streamsize>(payload.size()));
        }
        StfsFileEntry repl = package.GetFileEntry("empty.bin");
        package.ReplaceFile(Utils::PathToUtf8(replPath), &repl, "empty.bin");
        CHECK(package.GetFileEntry("empty.bin").fileSize == 0x1234,
              "STFS replaces a zero-byte file");
        fs::remove(replPath, ignored);

        // Removing an empty file must not walk a chain it does not own.
        package.RemoveFile(package.GetFileEntry("empty.bin"));
        CHECK(!package.FileExists("empty.bin"), "STFS removes a zero-byte file");

        // Older packages use 0x7FFFFF as the start block of an empty file.
        package.InjectData(data.data(), 0, "empty2.bin");
        StfsFileEntry oldEmpty = package.GetFileEntry("empty2.bin");
        oldEmpty.startingBlockNum = 0x7FFFFF;
        package.RemoveFile(oldEmpty);
        CHECK(!package.FileExists("empty2.bin"),
              "STFS removes an empty file with an old start block");
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS chain test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS chain test threw: %s)\n", e.what());
    }
    CHECK(completed, "STFS chain test completes");

    fs::remove(path, ignored);
}

// The chunk size used to be computed once from the starting offset, so any
// read or write that started mid-block crossed into the next physical block
// after the first chunk.
TEST(Stfs, UnalignedIo)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("stfs_unaligned.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    // 0xB0 blocks crosses the 0xAA-block hash table; a 0x300 offset makes
    // the old fixed chunk (0xD00) straddle physical blocks.
    const std::size_t blockCount = 0xB0;
    std::vector<u8> data(blockCount * 0x1000);
    for (std::size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<u8>(i * 7 + 3);

    bool completed = false;
    try
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        package.InjectData(data.data(), static_cast<u32>(data.size()), "big.bin");

        std::vector<u8> neighbour(0x1000, 0xC7);
        package.InjectData(neighbour.data(), static_cast<u32>(neighbour.size()), "neighbour.bin");

        const std::size_t offset = 0x300;
        std::unique_ptr<StfsIO> io(package.GetStfsIO("big.bin"));

        std::vector<u8> read(data.size() - offset);
        io->SetPosition(offset);
        io->ReadBytes(read.data(), static_cast<u32>(read.size()));
        CHECK(std::equal(read.begin(), read.end(),
                         data.begin() + static_cast<std::vector<u8>::difference_type>(offset)),
              "StfsIO unaligned read across a hash table");

        // A pure seek past EOF must not allocate or grow the file.
        io->SetPosition(static_cast<u64>(data.size()) + 0x10000);
        CHECK(io->Length() == data.size(), "StfsIO seek past EOF does not grow");
        CHECK(throws([&] {
            u8 one = 0;
            io->ReadBytes(&one, 1);
        }), "StfsIO read past EOF throws");

        // A write after a seek past EOF still grows and lands where asked.
        const std::size_t gap = 4;
        io->SetPosition(static_cast<u64>(data.size()) + gap);
        u8 appended = 0x5C;
        io->WriteBytes(&appended, 1);
        CHECK(io->Length() == data.size() + gap + 1,
              "StfsIO write after a seek past EOF grows");

        std::vector<u8> fill(data.size() - offset, 0xEE);
        io->SetPosition(offset);
        io->WriteBytes(fill.data(), static_cast<u32>(fill.size()));
        CHECK(io->GetPosition() == data.size(), "StfsIO unaligned write ends in place");
        io.reset();

        std::unique_ptr<StfsIO> checkIo(package.GetStfsIO("big.bin"));
        std::vector<u8> back(fill.size());
        checkIo->SetPosition(offset);
        checkIo->ReadBytes(back.data(), static_cast<u32>(back.size()));
        CHECK(back == fill, "StfsIO unaligned write across a hash table");

        std::vector<u8> head(offset);
        checkIo->SetPosition(0);
        checkIo->ReadBytes(head.data(), static_cast<u32>(head.size()));
        CHECK(std::equal(head.begin(), head.end(), data.begin()),
              "StfsIO unaligned write preserves the prefix");

        std::unique_ptr<StfsIO> neighbourIo(package.GetStfsIO("neighbour.bin"));
        std::vector<u8> neighbourBack(0x1000);
        neighbourIo->ReadBytes(neighbourBack.data(), 0x1000);
        CHECK(neighbourBack == neighbour, "StfsIO write does not corrupt a neighbour");

        // A seek before zero wraps the position; the following write must
        // be rejected instead of landing at a stale offset.
        checkIo->SetPosition(0);
        CHECK(throws([&] {
            checkIo->SetPosition(static_cast<u64>(-4), std::ios_base::cur);
            u8 one = 0xAB;
            checkIo->WriteBytes(&one, 1);
        }), "StfsIO rejects a write after a negative seek");
        checkIo->SetPosition(0);

        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS unaligned test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS unaligned test threw: %s)\n", e.what());
    }

    CHECK(completed, "STFS unaligned test completes");
    fs::remove(path, ignored);
}

TEST(Stfs, CountersAndResize)
{
    namespace fs = std::filesystem;
    std::error_code ignored;

    const fs::path growPath = TempPath("stfs_grow.bin");
    fs::remove(growPath, ignored);

    bool completed = false;
    try
    {
        // Appending grows the total; it never consumes a free block.
        StfsPackage package(Utils::PathToUtf8(growPath), StfsPackageFlags::Create);
        std::vector<u8> first(0x1000, 0x11);
        package.InjectData(first.data(), static_cast<u32>(first.size()), "grow.bin");

        const u32 allocatedBefore = package.metaData->stfsVolumeDescriptor.allocatedBlockCount;
        const u32 freeBefore = package.metaData->stfsVolumeDescriptor.unallocatedBlockCount;

        std::vector<u8> tail(0x1000, 0x33);
        std::unique_ptr<StfsIO> io(package.GetStfsIO("grow.bin"));
        io->SetPosition(0x1000);
        io->WriteBytes(tail.data(), static_cast<u32>(tail.size()));
        CHECK(package.metaData->stfsVolumeDescriptor.allocatedBlockCount == allocatedBefore + 1,
              "STFS append adds one allocated block");
        CHECK(package.metaData->stfsVolumeDescriptor.unallocatedBlockCount == freeBefore,
              "STFS append leaves the free count unchanged");

        // Reads must survive a Flush and another package operation moving
        // the shared IO handle.
        std::vector<u8> expected(first);
        expected.insert(expected.end(), tail.begin(), tail.end());
        std::vector<u8> got(expected.size());

        io->Flush();
        io->SetPosition(0);
        io->ReadBytes(got.data(), static_cast<u32>(got.size()));
        CHECK(got == expected, "StfsIO reads after Flush");

        package.InjectData(first.data(), static_cast<u32>(first.size()), "filler.bin");
        io->SetPosition(0);
        io->ReadBytes(got.data(), static_cast<u32>(got.size()));
        CHECK(got == expected, "StfsIO reads after another package operation");
        io.reset();
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS counter test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS counter test threw: %s)\n", e.what());
    }
    CHECK(completed, "STFS counter test completes");

    const fs::path shrinkPath = TempPath("stfs_shrink.bin");
    fs::remove(shrinkPath, ignored);
    completed = false;
    try
    {
        StfsPackage package(Utils::PathToUtf8(shrinkPath), StfsPackageFlags::Create);
        std::vector<u8> a(0x2000, 0x5A);
        std::vector<u8> filler(0x1000, 0xC3);
        package.InjectData(a.data(), static_cast<u32>(a.size()), "a.bin");
        package.InjectData(filler.data(), static_cast<u32>(filler.size()), "filler.bin");

        const u32 allocatedBefore = package.metaData->stfsVolumeDescriptor.allocatedBlockCount;
        const u32 freeBefore = package.metaData->stfsVolumeDescriptor.unallocatedBlockCount;

        std::unique_ptr<StfsIO> aio(package.GetStfsIO("a.bin"));
        aio->Resize(0x1000);

        CHECK(package.metaData->stfsVolumeDescriptor.allocatedBlockCount == allocatedBefore,
              "STFS shrink keeps the allocated total");
        CHECK(package.metaData->stfsVolumeDescriptor.unallocatedBlockCount == freeBefore + 1,
              "STFS shrink frees one block");

        std::vector<u8> firstBlock(0x1000);
        aio->SetPosition(0);
        aio->ReadBytes(firstBlock.data(), 0x1000);
        CHECK(std::equal(firstBlock.begin(), firstBlock.end(), a.begin()),
              "StfsIO reads after Resize");
        aio.reset();

        // The next allocation must not land on a block that still belongs
        // to filler.bin.
        std::vector<u8> later(0x1000, 0x77);
        package.InjectData(later.data(), static_cast<u32>(later.size()), "later.bin");

        std::unique_ptr<StfsIO> fillerIo(package.GetStfsIO("filler.bin"));
        std::vector<u8> fillerBack(0x1000);
        fillerIo->ReadBytes(fillerBack.data(), 0x1000);
        CHECK(fillerBack == filler, "STFS shrink does not recycle a live block");
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS shrink test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS shrink test threw: %s)\n", e.what());
    }
    CHECK(completed, "STFS shrink test completes");

    fs::remove(growPath, ignored);
    fs::remove(shrinkPath, ignored);
}

TEST(Stfs, CorruptChain)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("stfs_corruptchain.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    bool completed = false;
    try
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        std::vector<u8> data(0x1000, 0x99);
        package.InjectData(data.data(), static_cast<u32>(data.size()), "ok.bin");

        StfsFileEntry corrupt = package.GetFileEntry("ok.bin");
        corrupt.fileSize = 0x1000;
        corrupt.blocksForFile = 1;
        corrupt.startingBlockNum = kBlockChainTerminator;
        corrupt.blockChain.clear();

        std::unique_ptr<StfsIO> io(package.GetStfsIO(corrupt));
        CHECK(throws([&] {
            u8 one = 0;
            io->ReadBytes(&one, 1);
        }), "StfsIO rejects a chain shorter than the file size");
        CHECK(throws([&] {
            u8 one = 0;
            io->WriteBytes(&one, 1);
        }), "StfsIO refuses to grow a file with no blocks");
        io.reset();

        // A chain shorter than the size must not be resized: the shrink
        // loop would pop the chain empty and call back().
        StfsFileEntry shortEntry = package.GetFileEntry("ok.bin");
        shortEntry.fileSize = 0x2000; // claims two blocks, owns one
        std::unique_ptr<StfsIO> shortIo(package.GetStfsIO(shortEntry));
        CHECK(throws([&] { shortIo->Resize(0x3000); }),
              "StfsIO refuses to resize a chain that does not match its size");
        shortIo.reset();
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS corrupt chain test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS corrupt chain test threw: %s)\n", e.what());
    }

    CHECK(completed, "STFS corrupt chain test completes");
    fs::remove(path, ignored);
}

TEST(Stfs, CachedListing)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("stfs_cached.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    bool completed = false;
    try
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        std::vector<u8> seed(1, 0x11);
        std::vector<u8> tail(0x1000, 0x22);
        package.InjectData(seed.data(), 1, "a.bin");

        {
            std::unique_ptr<StfsIO> io(package.GetStfsIO("a.bin"));
            io->SetPosition(1);
            io->WriteBytes(tail.data(), static_cast<u32>(tail.size()));
            io->Flush();
            CHECK(package.GetFileEntry("a.bin").fileSize == 0x1001,
                  "StfsIO growth updates the cached entry");

            // CreateFolder rewrites the file table, moving every entry slot.
            package.CreateFolder("dir");
            io->SetPosition(0x1001);
            io->WriteBytes(tail.data(), static_cast<u32>(tail.size()));
        }

        StfsFileEntry file = package.GetFileEntry("a.bin");
        CHECK(file.fileSize == 0x2001, "StfsIO growth survives a table rewrite");
        CHECK(!XboxInternals::HasFlag(file.flags, FileEntryFlags::Folder), "the grown file is still a file");
        CHECK(file.blocksForFile == 3, "the grown file reports its new block count");

        StfsFileListing listing = package.GetFileListing();
        bool folderStillFolder = false;
        for (const StfsFileListing &folder : listing.folderEntries)
            if (folder.folder.name == "dir")
                folderStillFolder = XboxInternals::HasFlag(folder.folder.flags, FileEntryFlags::Folder);
        CHECK(folderStillFolder, "the folder entry is still a folder");

        std::unique_ptr<StfsIO> readBack(package.GetStfsIO("a.bin"));
        std::vector<u8> got(0x2001);
        readBack->ReadBytes(got.data(), static_cast<u32>(got.size()));
        CHECK(got[0] == 0x11, "the original byte survives growth");
        CHECK(std::equal(tail.begin(), tail.end(), got.begin() + 1),
              "the first append lands at offset 1");
        CHECK(std::equal(tail.begin(), tail.end(), got.begin() + 0x1001),
              "the second append lands after the table rewrite");
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS cached listing test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS cached listing test threw: %s)\n", e.what());
    }

    CHECK(completed, "STFS cached listing test completes");
    fs::remove(path, ignored);
}

TEST(Stfs, ReplaceFreesBlocks)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("stfs_replace.bin");
    const fs::path src = TempPath("stfs_replace_src.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    bool completed = false;
    try
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        std::vector<u8> big(0x3000, 0x11);
        std::vector<u8> filler(0x1000, 0x22);
        package.InjectData(big.data(), static_cast<u32>(big.size()), "a.bin");
        package.InjectData(filler.data(), static_cast<u32>(filler.size()), "filler.bin");

        const u32 freeBefore = package.metaData->stfsVolumeDescriptor.unallocatedBlockCount;
        const u32 allocatedBefore = package.metaData->stfsVolumeDescriptor.allocatedBlockCount;

        std::vector<u8> smaller(0x1000, 0x33);
        {
            std::ofstream out(src, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char *>(smaller.data()),
                    static_cast<std::streamsize>(smaller.size()));
        }

        StfsFileEntry a = package.GetFileEntry("a.bin");
        package.ReplaceFile(Utils::PathToUtf8(src), &a, "a.bin");
        CHECK(package.metaData->stfsVolumeDescriptor.unallocatedBlockCount == freeBefore + 2,
              "ReplaceFile frees the blocks it stops using");
        CHECK(package.metaData->stfsVolumeDescriptor.allocatedBlockCount == allocatedBefore,
              "ReplaceFile keeps the allocated total");

        std::unique_ptr<StfsIO> fillerIo(package.GetStfsIO("filler.bin"));
        std::vector<u8> fillerBack(0x1000);
        fillerIo->ReadBytes(fillerBack.data(), 0x1000);
        CHECK(fillerBack == filler, "ReplaceFile leaves the neighbour intact");
        fillerIo.reset();

        std::unique_ptr<StfsIO> aIo(package.GetStfsIO("a.bin"));
        std::vector<u8> aBack(0x1000);
        aIo->ReadBytes(aBack.data(), 0x1000);
        CHECK(aBack == smaller, "the smaller replacement reads back");
        aIo.reset();

        // Replacing with an empty file frees the last block and resets the start.
        {
            std::ofstream out(src, std::ios::binary | std::ios::trunc);
        }
        a = package.GetFileEntry("a.bin");
        package.ReplaceFile(Utils::PathToUtf8(src), &a, "a.bin");
        StfsFileEntry empty = package.GetFileEntry("a.bin");
        CHECK(empty.fileSize == 0 && empty.blocksForFile == 0,
              "an empty replacement has no blocks");
        CHECK(empty.startingBlockNum == kBlockChainTerminator,
              "an empty replacement starts at the terminator");
        CHECK(package.metaData->stfsVolumeDescriptor.unallocatedBlockCount == freeBefore + 3,
              "the empty replacement frees its last block");
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS replace test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS replace test threw: %s)\n", e.what());
    }

    CHECK(completed, "STFS replace test completes");
    fs::remove(path, ignored);
    fs::remove(src, ignored);
}

TEST(Stfs, ZeroBlockResize)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("stfs_zero.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    bool completed = false;
    try
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        std::vector<u8> data(0x2000, 0x66);
        package.InjectData(data.data(), static_cast<u32>(data.size()), "a.bin");

        const u32 freeBefore = package.metaData->stfsVolumeDescriptor.unallocatedBlockCount;

        std::unique_ptr<StfsIO> io(package.GetStfsIO("a.bin"));
        io->Resize(0);
        CHECK(io->Length() == 0, "Resize(0) clears the file size");

        StfsFileEntry emptied = package.GetFileEntry("a.bin");
        CHECK(emptied.blocksForFile == 0, "Resize(0) clears the block count");
        CHECK(emptied.startingBlockNum == kBlockChainTerminator,
              "Resize(0) resets the start block");
        CHECK(package.metaData->stfsVolumeDescriptor.unallocatedBlockCount == freeBefore + 2,
              "Resize(0) frees both blocks");

        // Writing to the emptied file must allocate a new first block.
        std::vector<u8> regrown(0x1234, 0x77);
        io->SetPosition(0);
        io->WriteBytes(regrown.data(), static_cast<u32>(regrown.size()));
        CHECK(io->Length() == 0x1234, "writing to an empty file grows it");
        io->SetPosition(0);
        std::vector<u8> back(0x1234);
        io->ReadBytes(back.data(), static_cast<u32>(back.size()));
        CHECK(back == regrown, "the regrown file reads back");
        io.reset();

        StfsPackage reopened(Utils::PathToUtf8(path));
        StfsFileEntry grown = reopened.GetFileEntry("a.bin");
        CHECK(grown.fileSize == 0x1234, "reopen sees the regrown size");
        CHECK(grown.blocksForFile == 2, "reopen sees both blocks");
        CHECK(grown.startingBlockNum != kBlockChainTerminator,
              "reopen sees the new start block");
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS zero resize test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS zero resize test threw: %s)\n", e.what());
    }

    CHECK(completed, "STFS zero resize test completes");
    fs::remove(path, ignored);
}

TEST(Stfs, CounterRepair)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("stfs_repair.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    const auto fnv = [](const fs::path &p) {
        std::ifstream in(p, std::ios::binary);
        u64 hash = 1469598103934665603ULL;
        char c;
        while (in.get(c))
        {
            hash ^= static_cast<u8>(c);
            hash *= 1099511628211ULL;
        }
        return hash;
    };

    bool completed = false;
    try
    {
        {
            StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
            std::vector<u8> data(0x1000, 0x42);
            package.InjectData(data.data(), static_cast<u32>(data.size()), "a.bin");
            package.metaData->stfsVolumeDescriptor.unallocatedBlockCount = 0xFFFFFFFF;
            package.metaData->WriteVolumeDescriptor();
        }

        const u64 sizeBefore = fs::file_size(path);
        const u64 hashBefore = fnv(path);

        {
            StfsPackage reopened(Utils::PathToUtf8(path));
            CHECK(reopened.metaData->stfsVolumeDescriptor.unallocatedBlockCount == 0,
                  "a wrapped free count is rebuilt from the hash tree");
        }

        CHECK(fs::file_size(path) == sizeBefore && fnv(path) == hashBefore,
              "opening a package does not rewrite the descriptor");

        // The repaired value is persisted by the next edit.
        {
            StfsPackage edited(Utils::PathToUtf8(path));
            std::vector<u8> more(0x1000, 0x43);
            edited.InjectData(more.data(), static_cast<u32>(more.size()), "b.bin");
        }

        StfsPackage reopened(Utils::PathToUtf8(path));
        CHECK(reopened.metaData->stfsVolumeDescriptor.unallocatedBlockCount == 0,
              "the repaired free count is persisted by the next edit");
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS counter repair test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS counter repair test threw: %s)\n", e.what());
    }

    CHECK(completed, "STFS counter repair test completes");
    fs::remove(path, ignored);
}

TEST(Stfs, NameCollisions)
{
    namespace fs = std::filesystem;

    const fs::path path = TempPath("stfs_collisions.bin");
    std::error_code ignored;
    fs::remove(path, ignored);

    bool completed = false;
    try
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        std::vector<u8> a(0x1000, 0x11);
        std::vector<u8> b(0x2000, 0x22);
        package.InjectData(a.data(), static_cast<u32>(a.size()), "a.bin");
        package.InjectData(b.data(), static_cast<u32>(b.size()), "b.bin");
        package.CreateFolder("dir");

        CHECK(throws([&] { package.RenameFile("b.bin", "a.bin"); }),
              "STFS rejects renaming onto an existing sibling");
        CHECK(throws([&] { package.RenameFile("B.BIN", "a.bin"); }),
              "STFS rejects a case-insensitive rename collision");

        // A case-only rename of the same entry is allowed.
        package.RenameFile("A.BIN", "a.bin");
        CHECK(package.GetFileEntry("A.BIN").name == "A.BIN",
              "STFS allows a case-only rename");
        CHECK(package.GetFileEntry("b.bin").fileSize == 0x2000,
              "the untouched sibling is unchanged");

        CHECK(throws([&] { package.CreateFolder("A.BIN"); }),
              "STFS rejects a folder named like a file");
        CHECK(throws([&] { package.InjectData(a.data(),
                static_cast<u32>(a.size()), "dir"); }),
              "STFS rejects injecting a file named like a folder");
        CHECK(throws([&] { package.InjectData(a.data(),
                static_cast<u32>(a.size()), "DIR"); }),
              "STFS rejects a case-insensitive file/folder collision");

        StfsFileListing listing = package.GetFileListing();
        CHECK(listing.fileEntries.size() == 2, "the listing still has two files");
        CHECK(listing.folderEntries.size() == 1, "the listing still has one folder");
        completed = true;
    }
    catch (const XboxInternals::Error &e)
    {
        std::fprintf(stderr, "  (STFS collision test threw: %s)\n", e.what());
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "  (STFS collision test threw: %s)\n", e.what());
    }

    CHECK(completed, "STFS collision test completes");
    fs::remove(path, ignored);
}

TEST(Stfs, InstallerDataRoundTrip)
{
    // WriteMetaData wrote the installer fields right after the title
    // thumbnail instead of at 0x971A, where they are read.
    const std::filesystem::path path = TempPath("stfs_installer.bin");
    std::error_code ignored;
    std::filesystem::remove(path, ignored);

    {
        // only the larger header has room for the installer data
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create | StfsPackageFlags::Female);
        package.metaData->contentType = ContentType::Installer;
        package.metaData->titleThumbnailImage = std::vector<u8>(0x20, 0xAB);
        package.metaData->titleThumbnailImageSize = 0x20;
        package.metaData->installerType = InstallerType::TitleUpdate;
        package.metaData->installerBaseVersion = {2, 0, 1234, 0};
        package.metaData->installerVersion = {2, 0, 5678, 1};
        package.metaData->WriteMetaData();
    }

    {
        StfsPackage package(Utils::PathToUtf8(path));
        EXPECT_EQ(package.metaData->installerType, InstallerType::TitleUpdate);
        EXPECT_EQ(package.metaData->installerBaseVersion.build, 1234);
        EXPECT_EQ(package.metaData->installerVersion.build, 5678);
        EXPECT_EQ(package.metaData->installerVersion.revision, 1);
        EXPECT_EQ(package.metaData->titleThumbnailImage, std::vector<u8>(0x20, 0xAB));
    }

    std::filesystem::remove(path, ignored);
}

// Removing the last file left nothing to write, so its entry stayed in the
// file table and the file was back after reopening.
TEST(Stfs, RemovingTheLastFile)
{
    const std::filesystem::path path = TempPath("stfs_remove_last.bin");
    std::error_code ignored;
    std::filesystem::remove(path, ignored);

    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        std::vector<u8> data(0xFFF, 0x5A);
        package.InjectData(data.data(), static_cast<u32>(data.size()), "a");
        package.RemoveFile("a");
    }

    {
        StfsPackage package(Utils::PathToUtf8(path));
        StfsFileListing listing = package.GetFileListing();
        EXPECT_TRUE(listing.fileEntries.empty());
        EXPECT_TRUE(listing.folderEntries.empty());
    }

    std::filesystem::remove(path, ignored);
}

// The file table holds 0x40 entries per block. Writing it once moved to the
// next block one folder early, so from the 64th folder on every entry sat one
// slot off and the second block overflowed.
TEST(Stfs, FileTableSpanningBlocks)
{
    std::error_code ignored;
    const std::filesystem::path path = TempPath("stfs_many_folders.bin");
    std::filesystem::remove(path, ignored);

    const std::vector<u8> data(0x1800, 0x5A);
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        for (int i = 0; i < 70; i++)
            package.CreateFolder("d" + std::to_string(i));
        package.InjectData(const_cast<u8*>(data.data()), static_cast<u32>(data.size()),
                "d68\\inside.bin");
        package.InjectData(const_cast<u8*>(data.data()), static_cast<u32>(data.size()), "root.bin");
    }

    {
        StfsPackage package(Utils::PathToUtf8(path));
        StfsFileListing listing = package.GetFileListing();
        EXPECT_EQ(listing.folderEntries.size(), 70u);
        for (int i = 0; i < 70; i++)
        {
            const std::string name = "d" + std::to_string(i);
            const bool found = std::any_of(listing.folderEntries.begin(), listing.folderEntries.end(),
                    [&](const StfsFileListing &folder) { return folder.folder.name == name; });
            CHECK(found, "every folder survives the table rewrite");
        }

        for (const char *file : {"d68\\inside.bin", "root.bin"})
        {
            CHECK(package.FileExists(file), "the file is found in its folder");
            std::unique_ptr<StfsIO> io(package.GetStfsIO(file));
            std::vector<u8> got(data.size());
            io->ReadBytes(got.data(), static_cast<u32>(got.size()));
            CHECK(got == data, "the file reads back intact");
        }
    }

    std::filesystem::remove(path, ignored);
}

namespace
{
    void PatchFile(const std::filesystem::path &path, std::streamoff offset, const std::vector<u8> &bytes)
    {
        std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
        file.seekp(offset);
        file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
}

// Each thumbnail has a fixed 0x4000-byte field. A size beyond the image read
// past it while saving, a larger image overwrote the next field, and a size
// read from the file was allocated as it was, up to 4 GiB.
TEST(Stfs, ThumbnailSizes)
{
    std::error_code ignored;
    const std::filesystem::path path = TempPath("stfs_thumbnails.bin");
    std::filesystem::remove(path, ignored);

    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        XContentHeader &header = *package.metaData;

        header.thumbnailImage.assign(0x20, 0xCD);
        header.thumbnailImageSize = 0x20 + 0x100;
        EXPECT_THROW(header.WriteMetaData(), XboxInternals::Error);

        header.thumbnailImage.assign(XContentHeader::kMaxThumbnailSize + 1, 0xCD);
        header.thumbnailImageSize = XContentHeader::kMaxThumbnailSize + 1;
        EXPECT_THROW(header.WriteMetaData(), XboxInternals::Error);

        header.thumbnailImage.assign(XContentHeader::kMaxThumbnailSize, 0xCD);
        header.thumbnailImageSize = XContentHeader::kMaxThumbnailSize;
        header.titleThumbnailImage.assign(0x20, 0xEF);
        header.titleThumbnailImageSize = 0x20;
        header.WriteMetaData();
    }

    {
        StfsPackage package(Utils::PathToUtf8(path));
        EXPECT_EQ(package.metaData->thumbnailImage,
                std::vector<u8>(XContentHeader::kMaxThumbnailSize, 0xCD));
        EXPECT_EQ(package.metaData->titleThumbnailImage, std::vector<u8>(0x20, 0xEF));
    }

    // the title thumbnail's size field, big endian, just past the field's end
    PatchFile(path, 0x1716, {0x00, 0x00, 0x40, 0x01});
    EXPECT_THROW(StfsPackage(Utils::PathToUtf8(path)), XboxInternals::Error);

    std::filesystem::remove(path, ignored);
}

// The file table's block chain was followed for the stored block count, up
// to 0xFFFF blocks, without noticing that it came back to a block. A small
// file then listed the same entries thousands of times, and sorting them into
// folders took quadratic time: opening the package hung.
TEST(Stfs, FileTableChainLoop)
{
    std::error_code ignored;
    const std::filesystem::path path = TempPath("stfs_table_loop.bin");
    std::filesystem::remove(path, ignored);

    u32 firstTableBlock = 0;
    u32 hashEntry = 0;
    {
        // 70 folders take two table blocks
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        for (int i = 0; i < 70; i++)
            package.CreateFolder("d" + std::to_string(i));
        ASSERT_EQ(package.metaData->stfsVolumeDescriptor.fileTableBlockCount, 2);
        firstTableBlock = package.metaData->stfsVolumeDescriptor.fileTableBlockNum;
        hashEntry = package.GetHashAddressOfBlock(firstTableBlock);
    }

    // point the first table block's next block back at itself
    PatchFile(path, hashEntry + 0x15, {static_cast<u8>(firstTableBlock >> 16),
            static_cast<u8>(firstTableBlock >> 8), static_cast<u8>(firstTableBlock)});
    try
    {
        StfsPackage package(Utils::PathToUtf8(path));
        ADD_FAILURE() << "a looping file table opened";
    }
    catch (const XboxInternals::Error &error)
    {
        EXPECT_NE(std::string(error.what()).find("loops"), std::string::npos) << error.what();
    }

    std::filesystem::remove(path, ignored);
}

// Folders nested deeper than the listing can be read back are refused when
// they are made, so a package Velocity wrote always opens again.
TEST(Stfs, FolderNestingLimit)
{
    std::error_code ignored;
    const std::filesystem::path path = TempPath("stfs_nesting.bin");
    std::filesystem::remove(path, ignored);

    std::string deepest;
    {
        StfsPackage package(Utils::PathToUtf8(path), StfsPackageFlags::Create);
        std::string folder;
        bool refused = false;
        for (int depth = 1; depth <= 200 && !refused; depth++)
        {
            const std::string next = folder.empty() ? "f" : folder + "\\f";
            try
            {
                package.CreateFolder(next);
                folder = next;
            }
            catch (const XboxInternals::Error &)
            {
                refused = true;
            }
        }
        EXPECT_TRUE(refused);
        deepest = folder;
        u8 byte = 0x5A;
        package.InjectData(&byte, 1, deepest + "\\file.bin");
    }

    {
        StfsPackage package(Utils::PathToUtf8(path));
        EXPECT_TRUE(package.FileExists(deepest + "\\file.bin"));
    }

    std::filesystem::remove(path, ignored);
}
