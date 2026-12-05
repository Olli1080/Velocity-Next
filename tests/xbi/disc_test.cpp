// SVOD layout and multipart packages, and the ASF probe.

#include <XboxInternals/Error.h>
#include <XboxInternals/Utils.h>
#include <XboxInternals/Disc/Asf.h>
#include <XboxInternals/Disc/Svod.h>
#include <XboxInternals/Disc/SvodLayout.h>
#include <XboxInternals/IO/MemoryIO.h>

#include <botan/hash.h>

#include "test_helpers.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

using namespace XboxInternals;

using namespace XbiTest;

namespace
{
void sha1Bytes(const u8 *data, std::size_t length, u8 out[0x14])
{
    const auto hash = Botan::HashFunction::create_or_throw("SHA-1");
    hash->update(data, length);
    hash->final(out);
}
} // namespace

TEST(Svod, Layout)
{
    using namespace XboxInternals::SvodLayout;

    CHECK(!IsEnhanced(0x00) && IsEnhanced(0x40) && !IsEnhanced(0x80) &&
          IsEnhanced(0xC0), "SVOD enhanced flag is bit 6 only");

    CHECK(DataBlockOffset(0x123456, false) == 0x56,
          "legacy SVOD uses one byte of dataBlockOffset");
    CHECK(DataBlockOffset(0x123456, true) == 0x123456,
          "enhanced SVOD uses 24 bits of dataBlockOffset");

    // SvodReadBackingBlocks: data block b -> b + b/204 + 2 blocks.
    CHECK(DataBlockAddress(0) == 0x2000, "SVOD data block 0 is at 0x2000");
    CHECK(DataBlockAddress(203) == 0xCD000, "SVOD last block of group 0");
    CHECK(DataBlockAddress(204) == 0xCF000, "SVOD first block of group 1");
    CHECK(DataBlockAddress(41411) == 0xA28F000, "SVOD last data block of a part");

    // GDF volume descriptor (volume block 16) after the skip and the
    // enhanced one-block shift; the kernel aliases it to data block 0 once
    // the skipped prefix covers it.
    u32 header = 0;
    CHECK(GdfHeaderBlock(0, false, &header) && header == 16, "legacy GDF header block");
    CHECK(GdfHeaderBlock(4, false, &header) && header == 12, "legacy GDF header after skip");
    CHECK(!GdfHeaderBlock(17, false, &header), "legacy GDF header inside the prefix");
    CHECK(GdfHeaderBlock(0, true, &header) && header == 17, "enhanced GDF header block");
    CHECK(GdfHeaderBlock(16, true, &header) && header == 1, "enhanced header at 17-D");
    CHECK(GdfHeaderBlock(17, true, &header) && header == 0, "enhanced header alias");
    CHECK(GdfHeaderBlock(20, true, &header) && header == 0, "enhanced header still aliased");

    struct MapCase
    {
        u32 sector;
        u32 dataBlockOffset;
        bool enhanced;
        bool valid;
        u32 address;
        u32 part;
    };

    const u32 partSectors = static_cast<u32>(kSectorsPerPart); // 0x14388
    const MapCase cases[] = {
        // Legacy: sector 0 is data block 0, no shift.
        {0, 0, false, true, 0x2000, 0},
        {0x198, 0, false, true, 0xCF000, 0},               // block 204, group 1
        {partSectors - 2, 0, false, true, 0xA28F000, 0},   // last block of part 0
        {partSectors - 1, 0, false, true, 0xA28F800, 0},   // second half of it
        {partSectors, 0, false, true, 0x2000, 1},          // first block of part 1
        // Enhanced: one block of shift, applied before the part split.
        {0, 0, true, true, 0x3000, 0},
        {0x198, 0, true, true, 0xD0000, 0},                // block 205, group 1
        {partSectors - 4, 0, true, true, 0xA28F000, 0},    // block 41411, last of part 0
        {partSectors - 3, 0, true, true, 0xA28F800, 0},
        {partSectors - 2, 0, true, true, 0x2000, 1},       // block 41412 opens part 1
        // dataBlockOffset skips sectors, and enhanced volume block 16 is
        // aliased onto data block 0 when the prefix covers it.
        {7, 4, false, false, 0, 0},
        {8, 4, false, true, 0x2000, 0},
        {31, 17, true, false, 0, 0},                       // zero-filled prefix
        {32, 17, true, true, 0x2000, 0},                   // volume block 16 -> block 0
        {33, 17, true, true, 0x2800, 0},
        {34, 17, true, true, 0x3000, 0},                   // volume block 17 -> block 1
    };

    for (const auto &c : cases)
    {
        u32 address = 0, part = 0;
        const bool ok = XboxInternals::SvodLayout::Map(
                c.sector, c.dataBlockOffset, c.enhanced, &address, &part);

        CHECK(ok == c.valid, "SVOD map validity matches the kernel");
        if (ok && c.valid)
        {
            CHECK(address == c.address, "SVOD map address matches the kernel");
            CHECK(part == c.part, "SVOD map part matches the kernel");
        }
    }

    // The volume bound: 40 data blocks = 80 sectors.
    u32 boundAddress = 0, boundPart = 0;
    CHECK(XboxInternals::SvodLayout::Map(0, 0, false, &boundAddress, &boundPart, 40),
          "SVOD volume accepts sector 0");
    CHECK(XboxInternals::SvodLayout::Map(0x4F, 0, false, &boundAddress, &boundPart, 40),
          "SVOD volume accepts its last sector");
    CHECK(!XboxInternals::SvodLayout::Map(0x50, 0, false, &boundAddress, &boundPart, 40),
          "SVOD volume rejects the first sector past the end");
    CHECK(!XboxInternals::SvodLayout::Map(0x198, 0, false, &boundAddress, &boundPart, 40),
          "SVOD volume rejects a sector in a later part");

    CHECK(BytesUntilHashBlock(0x2000) == 0xCC000, "SVOD chunk starts a group");
    CHECK(BytesUntilHashBlock(0xCDFFF) == 1, "SVOD chunk ends before the hash block");
    CHECK(BytesUntilHashBlock(0xCE000) == 0, "SVOD level-0 block is not data");
    CHECK(BytesUntilHashBlock(0xCF000) == 0xCC000, "SVOD chunk restarts after a hash block");
    CHECK(BytesUntilHashBlock(0xA28F000) == 0x1000, "SVOD chunk stops at the part end");
}

TEST(Svod, DescriptorEndianness)
{
    // SvodCreateDevice: dataBlockCount is big-endian, dataBlockOffset is
    // little-endian (and only its low byte is used for legacy packages).
    std::vector<u8> buffer(0x379 + sizeof(SvodVolumeDescriptor), 0);
    buffer[0x379] = 0x24;
    buffer[0x37A] = 0x01;
    buffer[0x391] = 0x40;                     // enhanced
    buffer[0x392] = 0x00;                     // dataBlockCount = 0x000102 (BE)
    buffer[0x393] = 0x01;
    buffer[0x394] = 0x02;
    buffer[0x395] = 0x11;                     // dataBlockOffset = 0x000011 (LE)
    buffer[0x396] = 0x00;
    buffer[0x397] = 0x00;

    MemoryIO io(buffer.data(), buffer.size());
    SvodVolumeDescriptor descriptor{};
    ReadSvodVolumeDescriptorEx(&descriptor, &io);

    CHECK(static_cast<u32>(descriptor.dataBlockCount) == 0x102,
          "SVOD dataBlockCount is big-endian");
    CHECK(static_cast<u32>(descriptor.dataBlockOffset) == 0x11,
          "SVOD dataBlockOffset is little-endian");

    std::vector<u8> written(0x379 + sizeof(SvodVolumeDescriptor), 0);
    MemoryIO out(written.data(), written.size());
    WriteSvodVolumeDescriptorEx(&descriptor, &out);
    CHECK(written[0x395] == 0x11 && written[0x396] == 0x00 && written[0x397] == 0x00,
          "SVOD dataBlockOffset is written little-endian");
}

TEST(Asf, Probe)
{
    const u8 headerGuid[16] = {
        0x30, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11,
        0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C
    };
    const u8 encryptionGuid[16] = {
        0xFB, 0xB3, 0x11, 0x22, 0x23, 0xBD, 0xD2, 0x11,
        0xB4, 0xB7, 0x00, 0xA0, 0xC9, 0x55, 0xFC, 0x6E
    };

    auto makeHeader = [&](bool encrypted) {
        std::vector<u8> data(0x100, 0);
        std::memcpy(data.data(), headerGuid, sizeof(headerGuid));
        const u64 size = data.size();
        for (int i = 0; i < 8; ++i)
            data[0x10 + i] = static_cast<u8>((size >> (8 * i)) & 0xFF);
        data[0x18] = 1;    // one header object
        if (encrypted)
            std::memcpy(data.data() + 0x30, encryptionGuid, sizeof(encryptionGuid));
        return data;
    };

    std::vector<u8> clean = makeHeader(false);
    MemoryIO cleanIo(clean.data(), clean.size());
    CHECK(XboxInternals::Asf::IsAsf(&cleanIo), "ASF header is recognised");
    CHECK(!XboxInternals::Asf::IsDrmProtected(&cleanIo), "clean ASF is not DRM protected");
    CHECK(cleanIo.GetPosition() == 0, "ASF probe restores the position");

    std::vector<u8> encrypted = makeHeader(true);
    MemoryIO encryptedIo(encrypted.data(), encrypted.size());
    CHECK(XboxInternals::Asf::IsDrmProtected(&encryptedIo),
          "ASF content encryption is detected");
    CHECK(encryptedIo.GetPosition() == 0, "ASF DRM probe restores the position");

    std::vector<u8> notAsf(0x100, 0xAA);
    MemoryIO otherIo(notAsf.data(), notAsf.size());
    CHECK(!XboxInternals::Asf::IsAsf(&otherIo), "non-ASF data is rejected");
    CHECK(!XboxInternals::Asf::IsDrmProtected(&otherIo), "non-ASF data is not DRM protected");
}

TEST(Svod, MultipartRehash)
{
    namespace fs = std::filesystem;
    using namespace XboxInternals::SvodLayout;

    const fs::path dir = TempPath("svod_multipart");
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir / "package.data", ec);
    if (ec)
    {
        CHECK(false, "SVOD test directory can be created");
        return;
    }

    std::vector<u8> part0(42 * 0x1000, 0);
    std::vector<u8> part1(12 * 0x1000, 0);

    const std::size_t gdf = static_cast<std::size_t>(DataBlockAddress(16));
    std::fill(part0.begin() + gdf, part0.begin() + gdf + 0x800, 0xFF);
    std::memcpy(part0.data() + gdf, "MICROSOFT*XBOX*MEDIA", 0x14);
    putLE32(part0, gdf + 0x14, 33);   // root sector
    putLE32(part0, gdf + 0x18, 0x800);

    const std::size_t root = gdf + 0x800;
    std::fill(part0.begin() + root, part0.begin() + gdf + 0x1000, 0xFF);
    putLE32(part0, root + 0x00, 0);
    putLE32(part0, root + 0x04, 34);
    putLE32(part0, root + 0x08, 4);
    part0[root + 0x0C] = 0x20;
    part0[root + 0x0D] = 8;
    std::memcpy(part0.data() + root + 0x0E, "TEST.BIN", 8);
    putLE32(part0, root + 0x18, 0xFFFFFFFF);
    std::memcpy(part0.data() + DataBlockAddress(17), "TEST", 4);

    // Build part 0's hash tree, then link part 1's master block.
    u8 level0[0x1000] = {};
    for (u32 block = 0; block < 40; ++block)
        sha1Bytes(part0.data() + DataBlockAddress(block), 0x1000,
                  level0 + block * 0x14);

    std::memcpy(part0.data() + 0x1000, level0, 0x1000);

    u8 master[0x14];
    sha1Bytes(level0, 0x1000, master);
    std::memcpy(part0.data(), master, 0x14);

    std::vector<u8> zeroMaster(0x1000, 0);
    u8 part1MasterHash[0x14];
    sha1Bytes(zeroMaster.data(), zeroMaster.size(), part1MasterHash);
    std::memcpy(part0.data() + 4060, part1MasterHash, 0x14);

    u8 rootHash[0x14];
    sha1Bytes(part0.data(), 0x1000, rootHash);

    // Corrupt one data block without touching the master/level-0 hashes. The
    // constructor's root check still passes, Verify() fails, and Rehash must
    // repair it. This makes a no-op Rehash fail the test as well.
    part0[static_cast<std::size_t>(DataBlockAddress(1))] ^= 0xFF;

    std::vector<u8> header(0xB000, 0);
    putBE32(header, 0x000, 0x434F4E20); // CON
    putBE32(header, 0x01C, 1);          // certificate console type: Retail
    putBE32(header, 0x340, 0xB000);     // header size
    putBE32(header, 0x344, 0x7000);     // GameOnDemand
    putBE32(header, 0x348, 2);          // metadata version
    putBE32(header, 0x3A9, 1);          // FileSystemSVOD

    header[0x379] = 0x24;               // volume descriptor size
    std::memcpy(header.data() + 0x37D, rootHash, 0x14);
    header[0x391] = 0;                  // flags
    header[0x392] = 0;                  // dataBlockCount = 40, big-endian 24-bit
    header[0x393] = 0;
    header[0x394] = 40;
    header[0x395] = 0;                  // dataBlockOffset = 0, little-endian 24-bit
    header[0x396] = 0;
    header[0x397] = 0;
    putBE32(header, 0x39D, 2);          // two parts
    putBE64(header, 0x3A1, part0.size() + part1.size());

    bool written = writeTestFile(dir / "package", header) &&
                   writeTestFile(dir / "package.data" / "Data0000", part0) &&
                   writeTestFile(dir / "package.data" / "Data0001", part1);
    CHECK(written, "SVOD multipart fixture can be written");

    if (written)
    {
        bool ok = false;
        try
        {
            SVOD svod(Utils::PathToUtf8(dir / "package"), nullptr, false);
            CHECK(svod.GetSectorCount() == 80, "SVOD multipart sector count");
            const bool before = svod.Verify();
            svod.Rehash();
            ok = !before && svod.Verify();
        }
        catch (const XboxInternals::Error &error)
        {
            std::fprintf(stderr, "  (SVOD multipart threw: %s)\n", error.what());
        }
        catch (const std::exception &error)
        {
            std::fprintf(stderr, "  (SVOD multipart threw: %s)\n", error.what());
        }
        CHECK(ok, "SVOD multipart Rehash then Verify");
    }

    fs::remove_all(dir, ec);
}
