// xbstore-cli: list, plan and extract Xbox 360 disc images you dumped from your own discs.
//
//   xbstore-cli list    [--json] <iso>
//   xbstore-cli plan    [--json] [options] <iso>...
//   xbstore-cli extract --out <dir> [options] <iso>...
//   xbstore-cli header  --json <package>...        (only when built with Botan, see CMakeLists.txt)
//
// options: --set <TopLevelName>=games|content|skip   (applies to every disc; repeatable)
//          --prefix-len <n>   on-console path length in front of a planned path (FATX limit 240)
//          --ignore-fatx-errors   extract even if the plan violates FATX limits
//
// Exit codes: 0 ok, 1 usage or I/O error, 2 plan has FATX errors (plan) / extraction refused.

#include "discextractplan.h"

#include <XboxInternals/Disc/ISO.h>

#ifdef XBSTORE_WITH_HEADER
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/Stfs/XContentHeader.h>

#include <botan/hash.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#endif

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace DiscExtract;
using XboxInternals::Iso::IsoEntry;
using XboxInternals::Iso::IsoImage;

namespace
{

struct Options
{
    bool json = false;
    bool ignoreFatxErrors = false;
    size_t prefixLen = 0;
    std::string outDir;
    std::map<std::string, Target> overrides;
    std::vector<std::string> isos;
};

const char *targetName(Target t)
{
    switch (t)
    {
    case Target::Games: return "games";
    case Target::Content: return "content";
    case Target::Skip: return "skip";
    }
    return "games";
}

bool parseTarget(const std::string &text, Target &out)
{
    if (text == "games") out = Target::Games;
    else if (text == "content") out = Target::Content;
    else if (text == "skip") out = Target::Skip;
    else return false;
    return true;
}

bool isValidUtf8(const std::string &s)
{
    size_t i = 0;
    while (i < s.size())
    {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t extra = c < 0x80 ? 0 : (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xE ? 2 : (c >> 3) == 0x1E ? 3 : SIZE_MAX;
        if (extra == SIZE_MAX || i + extra >= s.size())
            return false;
        for (size_t k = 1; k <= extra; k++)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80)
                return false;
        i += extra + 1;
    }
    return true;
}

// Names come straight from the disc and need not be UTF-8. Keep valid UTF-8 as is; otherwise
// write every non-ASCII byte as the Unicode code point of the same value (Latin-1), so the
// JSON stays valid.
std::string jsonEscape(const std::string &s)
{
    std::string out;
    const bool utf8 = isValidUtf8(s);
    for (unsigned char c : s)
    {
        if (c >= 0x80 && !utf8)
        {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            out += buf;
            continue;
        }
        switch (c)
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20)
            {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", c);
                out += buf;
            }
            else
                out += static_cast<char>(c);
        }
    }
    return out;
}

void usage()
{
    std::fprintf(stderr,
        "usage:\n"
        "  xbstore-cli list    [--json] <iso>\n"
        "  xbstore-cli plan    [--json] [--set Name=games|content|skip] [--prefix-len N] <iso>...\n"
        "  xbstore-cli extract --out <dir> [--set ...] [--prefix-len N] [--ignore-fatx-errors] <iso>...\n"
        "  xbstore-cli header  --json <package>...\n");
}

bool parseArgs(int argc, char **argv, int first, Options &opt)
{
    for (int i = first; i < argc; i++)
    {
        std::string a = argv[i];
        auto value = [&](std::string &dst) -> bool
        {
            if (i + 1 >= argc)
                return false;
            dst = argv[++i];
            return true;
        };
        if (a == "--json")
            opt.json = true;
        else if (a == "--ignore-fatx-errors")
            opt.ignoreFatxErrors = true;
        else if (a == "--out")
        {
            if (!value(opt.outDir)) return false;
        }
        else if (a == "--prefix-len")
        {
            std::string v;
            if (!value(v)) return false;
            opt.prefixLen = static_cast<size_t>(std::strtoull(v.c_str(), nullptr, 10));
        }
        else if (a == "--set")
        {
            std::string v;
            if (!value(v)) return false;
            size_t eq = v.rfind('=');
            Target t;
            if (eq == std::string::npos || !parseTarget(v.substr(eq + 1), t))
            {
                std::fprintf(stderr, "bad --set value: %s\n", v.c_str());
                return false;
            }
            opt.overrides[v.substr(0, eq)] = t;
        }
        else if (a.rfind("--", 0) == 0)
        {
            std::fprintf(stderr, "unknown option: %s\n", a.c_str());
            return false;
        }
        else
            opt.isos.push_back(a);
    }
    return true;
}

struct Disc
{
    std::string path;
    std::unique_ptr<IsoImage> image;
    std::vector<IsoEntry> entries;
};

bool openDiscs(const std::vector<std::string> &paths, std::vector<Disc> &discs)
{
    for (const auto &p : paths)
    {
        Disc d;
        d.path = p;
        d.image = std::make_unique<IsoImage>();
        if (!d.image->open(p))
        {
            std::fprintf(stderr, "cannot open image: %s\n", p.c_str());
            return false;
        }
        d.entries = d.image->listEntries();
        if (d.entries.empty())
        {
            std::fprintf(stderr, "no files found in image (not an Xbox disc image?): %s\n", p.c_str());
            return false;
        }
        discs.push_back(std::move(d));
    }
    return true;
}

Plan makePlan(const std::vector<Disc> &discs, const Options &opt)
{
    std::vector<std::vector<IsoEntry>> entryLists;
    std::vector<std::map<std::string, Target>> targets;
    for (const auto &d : discs)
    {
        entryLists.push_back(d.entries);
        targets.push_back(opt.overrides);
    }
    return buildPlan(entryLists, targets);
}

int cmdList(const Options &opt)
{
    if (opt.isos.size() != 1)
    {
        usage();
        return 1;
    }
    std::vector<Disc> discs;
    if (!openDiscs(opt.isos, discs))
        return 1;
    Disc &d = discs[0];
    auto top = summarizeTopLevel(d.entries);

    if (opt.json)
    {
        std::printf("{\"image\":\"%s\",\"xgd\":\"%s\",\"top_level\":[", jsonEscape(d.path).c_str(),
                    jsonEscape(d.image->GetXGDVersion()).c_str());
        for (size_t i = 0; i < top.size(); i++)
            std::printf("%s{\"name\":\"%s\",\"directory\":%s,\"files\":%llu,\"bytes\":%llu,\"default_target\":\"%s\"}",
                        i ? "," : "", jsonEscape(top[i].name).c_str(), top[i].isDirectory ? "true" : "false",
                        (unsigned long long)top[i].fileCount, (unsigned long long)top[i].totalSize,
                        targetName(classifyTopLevel(top[i].name, true)));
        std::printf("]}\n");
        return 0;
    }

    std::printf("%s\nXGD version: %s\n\n", d.path.c_str(), d.image->GetXGDVersion().c_str());
    std::printf("%-32s %8s %14s  %s\n", "top-level entry", "files", "bytes", "default target");
    for (const auto &t : top)
        std::printf("%-32s %8llu %14llu  %s\n", t.name.c_str(), (unsigned long long)t.fileCount,
                    (unsigned long long)t.totalSize, targetName(classifyTopLevel(t.name, true)));
    return 0;
}

void printViolationsText(const std::vector<FatxViolation> &v)
{
    for (const auto &x : v)
        std::printf("  [%s] %s/%s: %s\n", x.severity == FatxSeverity::Error ? "error" : "warn",
                    targetName(x.target), x.path.c_str(), x.reason.c_str());
}

int cmdPlan(const Options &opt)
{
    if (opt.isos.empty())
    {
        usage();
        return 1;
    }
    std::vector<Disc> discs;
    if (!openDiscs(opt.isos, discs))
        return 1;
    Plan plan = makePlan(discs, opt);
    FatxLimits limits;
    limits.pathPrefixLength = opt.prefixLen;
    auto violations = validateFatx(plan, limits);
    bool errors = hasFatxErrors(violations);

    if (opt.json)
    {
        std::printf("{\"files\":%zu,\"games_bytes\":%llu,\"content_bytes\":%llu,\"collisions\":%zu,\"rejected\":[",
                    plan.files.size(), (unsigned long long)plan.gamesBytes, (unsigned long long)plan.contentBytes,
                    plan.collisions);
        for (size_t i = 0; i < plan.rejected.size(); i++)
            std::printf("%s\"%s\"", i ? "," : "", jsonEscape(plan.rejected[i]).c_str());
        std::printf("],\"fatx_ok\":%s,\"violations\":[", errors ? "false" : "true");
        for (size_t i = 0; i < violations.size(); i++)
            std::printf("%s{\"severity\":\"%s\",\"target\":\"%s\",\"path\":\"%s\",\"reason\":\"%s\"}", i ? "," : "",
                        violations[i].severity == FatxSeverity::Error ? "error" : "warning",
                        targetName(violations[i].target), jsonEscape(violations[i].path).c_str(),
                        jsonEscape(violations[i].reason).c_str());
        // Where each planned file lies in its image: files on a disc are stored in one piece, so a server can serve
        // them straight from the image (disc = index of the image as given, offset = byte address in that file).
        std::printf("],\"entries\":[");
        bool first = true;
        for (const auto &f : plan.files)
        {
            if (f.target == Target::Skip)
                continue;
            std::printf("%s{\"disc\":%zu,\"offset\":%llu,\"size\":%llu,\"target\":\"%s\",\"path\":\"%s\"}",
                        first ? "" : ",", f.discIndex, (unsigned long long)f.entry.offset,
                        (unsigned long long)f.entry.size, targetName(f.target), jsonEscape(f.relPath).c_str());
            first = false;
        }
        std::printf("]}\n");
    }
    else
    {
        std::printf("files: %zu   games: %llu bytes   content: %llu bytes   collisions: %zu   rejected: %zu\n",
                    plan.files.size(), (unsigned long long)plan.gamesBytes, (unsigned long long)plan.contentBytes,
                    plan.collisions, plan.rejected.size());
        for (const auto &r : plan.rejected)
            std::printf("  rejected (unsafe path): %s\n", r.c_str());
        std::printf("FATX check: %s (%zu finding(s))\n", errors ? "ERRORS" : "ok", violations.size());
        printViolationsText(violations);
    }
    return errors ? 2 : 0;
}

int cmdExtract(const Options &opt)
{
    if (opt.isos.empty() || opt.outDir.empty())
    {
        usage();
        return 1;
    }
    std::vector<Disc> discs;
    if (!openDiscs(opt.isos, discs))
        return 1;
    Plan plan = makePlan(discs, opt);
    FatxLimits limits;
    limits.pathPrefixLength = opt.prefixLen;
    auto violations = validateFatx(plan, limits);
    if (hasFatxErrors(violations) && !opt.ignoreFatxErrors)
    {
        std::fprintf(stderr, "refusing to extract: the plan violates FATX limits (use plan to see details, "
                             "or --ignore-fatx-errors)\n");
        printViolationsText(violations);
        return 2;
    }
    if (!plan.rejected.empty())
        std::fprintf(stderr, "note: %zu entr%s with unsafe paths skipped\n", plan.rejected.size(),
                     plan.rejected.size() == 1 ? "y" : "ies");

    // The image library treats output directories as UTF-8 strings. Non-ASCII characters in
    // --out are only correct if the terminal passes UTF-8 (not guaranteed on Windows).
    std::string outBase = opt.outDir;
    while (outBase.size() > 1 && (outBase.back() == '/' || outBase.back() == '\\'))
        outBase.pop_back();
    size_t done = 0;
    for (const auto &f : plan.files)
    {
        // The image writes outputDir/<entry.path>; hand it the planned relative path instead of
        // the on-disc one so that e.g. the Content prefix is not repeated.
        IsoEntry entry = f.entry;
        entry.path = f.relPath;
        size_t slash = f.relPath.find_last_of('/');
        entry.name = slash == std::string::npos ? f.relPath : f.relPath.substr(slash + 1);

        std::string root = outBase + (f.target == Target::Games ? "/Games" : "/Content");
        if (!discs[f.discIndex].image->extractFile(entry, root))
        {
            std::fprintf(stderr, "\nextraction failed: %s (disc %zu)\n", f.relPath.c_str(), f.discIndex + 1);
            return 1;
        }
        done++;
        if (done % 50 == 0 || done == plan.files.size())
            std::fprintf(stderr, "\r%zu / %zu files", done, plan.files.size());
    }
    std::fprintf(stderr, "\n");
    std::printf("extracted %zu files to %s (games %llu bytes, content %llu bytes)\n", done, opt.outDir.c_str(),
                (unsigned long long)plan.gamesBytes, (unsigned long long)plan.contentBytes);
    return 0;
}

#ifdef XBSTORE_WITH_HEADER

// ---- header: what the XContent header (STFS/SVOD, LIVE/PIRS/CON) of a package says ----------------

std::string wideToUtf8(const std::wstring &w)
{
    std::string out;
    for (size_t i = 0; i < w.size(); i++)
    {
        uint32_t c = static_cast<uint32_t>(w[i]);
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < w.size())
        {
            uint32_t d = static_cast<uint32_t>(w[i + 1]);
            if (d >= 0xDC00 && d <= 0xDFFF)
            {
                c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
                i++;
            }
        }
        if (c >= 0xD800 && c <= 0xDFFF)
            c = 0xFFFD; // lone surrogate
        if (c < 0x80)
            out += static_cast<char>(c);
        else if (c < 0x800)
        {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
        else if (c < 0x10000)
        {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

std::string hexOf(const unsigned char *data, size_t len)
{
    static const char *digits = "0123456789ABCDEF";
    std::string out;
    for (size_t i = 0; i < len; i++)
    {
        out += digits[data[i] >> 4];
        out += digits[data[i] & 0xF];
    }
    return out;
}

std::string hex32(uint32_t v)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%08X", v);
    return buf;
}

const char *magicName(Magic m)
{
    switch (m)
    {
    case CON: return "CON ";
    case LIVE: return "LIVE";
    case PIRS: return "PIRS";
    }
    return "?";
}

const char *contentTypeName(u32 t)
{
    switch (t)
    {
    case SavedGame: return "saved_game";
    case MarketPlaceContent: return "marketplace_content";
    case Publisher: return "publisher";
    case Xbox360Title: return "xbox360_title";
    case IPTVPauseBuffer: return "iptv_pause_buffer";
    case InstalledGame: return "installed_game";
    case XboxOriginalGame: return "xbox_original_game";
    case GameOnDemand: return "game_on_demand";
    case AvatarAssetPack: return "avatar_asset_pack";
    case AvatarItem: return "avatar_item";
    case Profile: return "profile";
    case GamerPicture: return "gamer_picture";
    case Theme: return "theme";
    case CacheFile: return "cache_file";
    case StorageDownload: return "storage_download";
    case XboxSavedGame: return "xbox_saved_game";
    case XboxDownload: return "xbox_download";
    case GameDemo: return "game_demo";
    case Video: return "video";
    case GameTrailer: return "game_trailer";
    case Installer: return "installer";
    case ArcadeGame: return "arcade_game";
    case XNA: return "xna";
    case LicenseStore: return "license_store";
    case Movie: return "movie";
    case MusicVideo: return "music_video";
    case PodcastVideo: return "podcast_video";
    case ViralVideo: return "viral_video";
    case CommunityGame: return "community_game";
    case GamerTitle: return "gamer_title";
    case GameVideo: return "game_video";
    }
    return "unknown";
}

const char *installerTypeName(u32 t)
{
    switch (t)
    {
    case None: return "none";
    case SystemUpdate: return "system_update";
    case TitleUpdate: return "title_update";
    case SystemUpdateProgressCache: return "system_update_progress_cache";
    case TitleUpdateProgressCache: return "title_update_progress_cache";
    case TitleContentProgressCache: return "title_content_progress_cache";
    }
    return "unknown";
}

const char *licenseTypeName(u32 t)
{
    switch (t)
    {
    case Unused: return "unused";
    case Unrestricted: return "unrestricted";
    case ConsoleProfileLicense: return "console_profile";
    case WindowsProfileLicense: return "windows_profile";
    case ConsoleLicense: return "console";
    case MediaFlags: return "media_flags";
    case KeyVaultPrivileges: return "keyvault_privileges";
    case HyperVisorFlags: return "hypervisor_flags";
    case UserPrivileges: return "user_privileges";
    }
    return "unknown";
}

std::string versionText(const Version &v)
{
    char buf[40];
    std::snprintf(buf, sizeof buf, "%u.%u.%u.%u", v.major, v.minor, v.build, v.revision);
    return buf;
}

fs::path pathOf(const std::string &utf8)
{
    return fs::path(std::u8string(reinterpret_cast<const char8_t *>(utf8.data()), utf8.size()));
}

// Same range and algorithm as XContentHeader::FixHeaderHash, but only reads: SHA-1 over
// [0x344, header size rounded up to 4 KB), cut at the end of the file.
bool headerHashMatches(const std::string &path, u32 headerSize, const u8 *stored, uint64_t fileSize, bool &complete)
{
    uint64_t end = (static_cast<uint64_t>(headerSize) + 0xFFF) & 0xFFFFF000ull;
    complete = fileSize >= end;
    if (fileSize < end)
        end = fileSize;
    if (end < 0x344)
        return false;
    std::ifstream in(pathOf(path), std::ios::binary);
    if (!in)
        return false;
    std::vector<u8> data(static_cast<size_t>(end - 0x344));
    in.seekg(0x344);
    in.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(data.size()));
    if (static_cast<size_t>(in.gcount()) != data.size())
        return false;
    const auto sha1 = Botan::HashFunction::create_or_throw("SHA-1");
    sha1->update(data.data(), data.size());
    u8 digest[0x14];
    sha1->final(digest);
    return std::memcmp(digest, stored, 0x14) == 0;
}

void printHeaderJson(const std::string &path, XContentHeader &h, uint64_t fileSize)
{
    bool complete = false;
    bool hashOk = headerHashMatches(path, h.headerSize, h.headerHash, fileSize, complete);
    std::printf("{\"path\":\"%s\",\"size\":%llu,\"magic\":\"%s\",\"file_system\":\"%s\",", jsonEscape(path).c_str(),
                (unsigned long long)fileSize, magicName(h.magic), h.fileSystem == FileSystemSTFS ? "stfs" : "svod");
    std::printf("\"content_type\":%u,\"content_type_name\":\"%s\",\"title_id\":\"%s\",\"media_id\":\"%s\",",
                (unsigned)h.contentType, contentTypeName(h.contentType), hex32(h.titleID).c_str(),
                hex32(h.mediaID).c_str());
    std::printf("\"version\":%u,\"base_version\":%u,\"disc_number\":%u,\"disc_in_set\":%u,", (unsigned)h.version,
                (unsigned)h.baseVersion, (unsigned)h.discNumber, (unsigned)h.discInSet);
    std::printf("\"header_size\":%u,\"header_complete\":%s,\"header_hash_ok\":%s,", (unsigned)h.headerSize,
                complete ? "true" : "false", hashOk ? "true" : "false");
    std::printf("\"profile_id\":\"%s\",\"console_id\":\"%s\",\"data_file_count\":%u,",
                hexOf(h.profileID, 8).c_str(), hexOf(h.consoleID, 5).c_str(), (unsigned)h.dataFileCount);
    std::printf("\"display_name\":\"%s\",\"display_description\":\"%s\",\"publisher_name\":\"%s\",\"title_name\":\"%s\",",
                jsonEscape(wideToUtf8(h.displayName)).c_str(), jsonEscape(wideToUtf8(h.displayDescription)).c_str(),
                jsonEscape(wideToUtf8(h.publisherName)).c_str(), jsonEscape(wideToUtf8(h.titleName)).c_str());
    std::printf("\"installer_type\":\"%s\"", installerTypeName(h.installerType));
    if (h.installerType == TitleUpdate || h.installerType == SystemUpdate)
        std::printf(",\"installer_base_version\":\"%s\",\"installer_version\":\"%s\"",
                    versionText(h.installerBaseVersion).c_str(), versionText(h.installerVersion).c_str());
    std::printf(",\"licenses\":[");
    bool first = true;
    for (const auto &l : h.licenseData)
    {
        if (l.type == Unused && l.data == 0 && l.bits == 0 && l.flags == 0)
            continue;
        char data[24];
        std::snprintf(data, sizeof data, "%012llX", (unsigned long long)l.data);
        std::printf("%s{\"type\":%u,\"type_name\":\"%s\",\"data\":\"%s\",\"bits\":%u,\"flags\":%u}", first ? "" : ",",
                    (unsigned)l.type, licenseTypeName(l.type), data, (unsigned)l.bits, (unsigned)l.flags);
        first = false;
    }
    std::printf("]}");
}

// One entry per file; a file that is not a readable package gets {"path":..., "error":...}.
int cmdHeader(const Options &opt)
{
    if (opt.isos.empty() || !opt.json)
    {
        usage();
        return 1;
    }
    std::printf("{\"packages\":[");
    for (size_t i = 0; i < opt.isos.size(); i++)
    {
        const std::string &path = opt.isos[i];
        std::printf("%s", i ? "," : "");
        std::string error;
        try
        {
            uint64_t size = fs::file_size(pathOf(path));
            FileIO io(path);
            XContentHeader header(&io);
            printHeaderJson(path, header, size);
            continue;
        }
        catch (const std::string &e)
        {
            error = e;
        }
        catch (const std::exception &e)
        {
            error = e.what();
        }
        while (!error.empty() && (error.back() == '\n' || error.back() == ' '))
            error.pop_back();
        std::printf("{\"path\":\"%s\",\"error\":\"%s\"}", jsonEscape(path).c_str(), jsonEscape(error).c_str());
    }
    std::printf("]}\n");
    return 0;
}

#endif // XBSTORE_WITH_HEADER

}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        usage();
        return 1;
    }
    std::string cmd = argv[1];
    Options opt;
    if (!parseArgs(argc, argv, 2, opt))
    {
        usage();
        return 1;
    }
    if (cmd == "list") return cmdList(opt);
    if (cmd == "plan") return cmdPlan(opt);
    if (cmd == "extract") return cmdExtract(opt);
    if (cmd == "header")
    {
#ifdef XBSTORE_WITH_HEADER
        return cmdHeader(opt);
#else
        std::fprintf(stderr, "header: this build has no Botan; rebuild with the vcpkg toolchain (see xbstore-cli/CMakeLists.txt)\n");
        return 3;
#endif
    }
    usage();
    return 1;
}
