// xbstore-cli: list, plan and extract Xbox 360 disc images you dumped from your own discs.
//
//   xbstore-cli list    [--json] <iso>
//   xbstore-cli plan    [--json] [options] <iso>...
//   xbstore-cli extract --out <dir> [options] <iso>...
//   xbstore-cli header  --json <package>...        (only when built with Botan, see CMakeLists.txt)
//   xbstore-cli resource --out <file> <default.xex>   the title's resource (XDBF: its names and icon)
//   xbstore-cli profile --json <package>              gamertag and XUID of a profile
//
// options: --set <TopLevelName>=games|content|skip   (applies to every disc; repeatable)
//          --prefix-len <n>   on-console path length in front of a planned path (FATX limit 240)
//          --ignore-fatx-errors   extract even if the plan violates FATX limits
//
// `xbstore-cli --help` and `xbstore-cli <command> --help` print the same from the CLI11 definitions in main().
//
// Exit codes: 0 ok, 1 usage or I/O error, 2 plan has FATX errors (plan) / extraction refused / no such resource.

#include "discextractplan.h"

#include <XboxInternals/Disc/ISO.h>
#include <XboxInternals/Xex/Xex.h>

#include <CLI/CLI.hpp>
#include <nlohmann/json.hpp>

#include <XboxInternals/Error.h>
#include <XboxInternals/IO/FileIO.h>
#include <XboxInternals/Hex.h>
#include <XboxInternals/Stfs/XContentHeader.h>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Account/Account.h>
#include <XboxInternals/Utils.h>

#include <botan/hash.h>

#include <algorithm>
#include <cstring>
#include <fstream>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace XboxInternals;

namespace fs = std::filesystem;
using namespace DiscExtract;
using XboxInternals::Iso::IsoEntry;
using XboxInternals::Iso::IsoImage;

// Keys keep the order they are written in, as before the move to nlohmann-json.
using Json = nlohmann::ordered_json;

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

// Splits a --set value (Name=games|content|skip) at its last '='.
bool parseOverride(const std::string &value, std::string &name, Target &target)
{
    const size_t eq = value.rfind('=');
    if (eq == std::string::npos || !parseTarget(value.substr(eq + 1), target))
        return false;
    name = value.substr(0, eq);
    return true;
}

// Names come straight from the disc and need not be UTF-8. Keep valid UTF-8 as is; otherwise
// read every byte as the Unicode code point of the same value (Latin-1), so the JSON stays
// valid and no byte is lost.
std::string jsonText(const std::string &s)
{
    if (isValidUtf8(s))
        return s;
    std::string out;
    for (unsigned char c : s)
    {
        if (c < 0x80)
            out += static_cast<char>(c);
        else
        {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

void printJson(const Json &j)
{
    // Compact, raw UTF-8. jsonText already made every string valid; replace is only a backstop.
    std::printf("%s\n", j.dump(-1, ' ', false, Json::error_handler_t::replace).c_str());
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
    std::vector<Disc> discs;
    if (!openDiscs(opt.isos, discs))
        return 1;
    Disc &d = discs[0];
    auto top = summarizeTopLevel(d.entries);

    if (opt.json)
    {
        Json topLevel = Json::array();
        for (const auto &t : top)
            topLevel.push_back({{"name", jsonText(t.name)},
                                {"directory", t.isDirectory},
                                {"files", static_cast<uint64_t>(t.fileCount)},
                                {"bytes", static_cast<uint64_t>(t.totalSize)},
                                {"default_target", targetName(classifyTopLevel(t.name, true))}});
        printJson({{"image", jsonText(d.path)},
                   {"xgd", jsonText(d.image->GetXGDVersion())},
                   {"top_level", std::move(topLevel)}});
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
        Json rejected = Json::array();
        for (const auto &r : plan.rejected)
            rejected.push_back(jsonText(r));

        Json findings = Json::array();
        for (const auto &v : violations)
            findings.push_back({{"severity", v.severity == FatxSeverity::Error ? "error" : "warning"},
                                {"target", targetName(v.target)},
                                {"path", jsonText(v.path)},
                                {"reason", jsonText(v.reason)}});

        // Where each planned file lies in its image: files on a disc are stored in one piece, so a server can serve
        // them straight from the image (disc = index of the image as given, offset = byte address in that file).
        Json entries = Json::array();
        for (const auto &f : plan.files)
        {
            if (f.target == Target::Skip)
                continue;
            entries.push_back({{"disc", f.discIndex},
                               {"offset", static_cast<uint64_t>(f.entry.offset)},
                               {"size", static_cast<uint64_t>(f.entry.size)},
                               {"target", targetName(f.target)},
                               {"path", jsonText(f.relPath)}});
        }

        printJson({{"files", plan.files.size()},
                   {"games_bytes", static_cast<uint64_t>(plan.gamesBytes)},
                   {"content_bytes", static_cast<uint64_t>(plan.contentBytes)},
                   {"collisions", plan.collisions},
                   {"rejected", std::move(rejected)},
                   {"fatx_ok", !errors},
                   {"violations", std::move(findings)},
                   {"entries", std::move(entries)}});
    }
    else
    {
        std::printf("files: %zu   games: %llu bytes   content: %llu bytes   collisions: %zu   rejected: %zu\n",
                    plan.files.size(), (unsigned long long)plan.gamesBytes, (unsigned long long)plan.contentBytes,
                    plan.collisions, plan.rejected.size());
        for (const auto &r : plan.rejected)
            std::printf("  rejected (unsafe or not UTF-8): %s\n", jsonText(r).c_str());
        std::printf("FATX check: %s (%zu finding(s))\n", errors ? "ERRORS" : "ok", violations.size());
        printViolationsText(violations);
    }
    return errors ? 2 : 0;
}

int cmdExtract(const Options &opt)
{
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
        std::fprintf(stderr, "note: %zu entr%s with unsafe or non-UTF-8 paths skipped\n", plan.rejected.size(),
                     plan.rejected.size() == 1 ? "y" : "ies");

    // The image library treats output directories as UTF-8 strings; main() makes the arguments
    // UTF-8 on Windows as well (CLI11's ensure_utf8).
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
    return Hex::Number(v, 8);
}

const char *magicName(Magic m)
{
    switch (m)
    {
    case Magic::CON: return "CON ";
    case Magic::LIVE: return "LIVE";
    case Magic::PIRS: return "PIRS";
    }
    return "?";
}

const char *contentTypeName(ContentType t)
{
    switch (t)
    {
    case ContentType::SavedGame: return "saved_game";
    case ContentType::MarketPlaceContent: return "marketplace_content";
    case ContentType::Publisher: return "publisher";
    case ContentType::Xbox360Title: return "xbox360_title";
    case ContentType::IPTVPauseBuffer: return "iptv_pause_buffer";
    case ContentType::InstalledGame: return "installed_game";
    case ContentType::XboxOriginalGame: return "xbox_original_game";
    case ContentType::GameOnDemand: return "game_on_demand";
    case ContentType::AvatarAssetPack: return "avatar_asset_pack";
    case ContentType::AvatarItem: return "avatar_item";
    case ContentType::Profile: return "profile";
    case ContentType::GamerPicture: return "gamer_picture";
    case ContentType::Theme: return "theme";
    case ContentType::CacheFile: return "cache_file";
    case ContentType::StorageDownload: return "storage_download";
    case ContentType::XboxSavedGame: return "xbox_saved_game";
    case ContentType::XboxDownload: return "xbox_download";
    case ContentType::GameDemo: return "game_demo";
    case ContentType::Video: return "video";
    case ContentType::GameTrailer: return "game_trailer";
    case ContentType::Installer: return "installer";
    case ContentType::ArcadeGame: return "arcade_game";
    case ContentType::XNA: return "xna";
    case ContentType::LicenseStore: return "license_store";
    case ContentType::Movie: return "movie";
    case ContentType::MusicVideo: return "music_video";
    case ContentType::PodcastVideo: return "podcast_video";
    case ContentType::ViralVideo: return "viral_video";
    case ContentType::CommunityGame: return "community_game";
    case ContentType::GamerTitle: return "gamer_title";
    case ContentType::GameVideo: return "game_video";
    }
    return "unknown";
}

const char *installerTypeName(InstallerType t)
{
    switch (t)
    {
    case InstallerType::None: return "none";
    case InstallerType::SystemUpdate: return "system_update";
    case InstallerType::TitleUpdate: return "title_update";
    case InstallerType::SystemUpdateProgressCache: return "system_update_progress_cache";
    case InstallerType::TitleUpdateProgressCache: return "title_update_progress_cache";
    case InstallerType::TitleContentProgressCache: return "title_content_progress_cache";
    }
    return "unknown";
}

const char *licenseTypeName(LicenseType t)
{
    switch (t)
    {
    case LicenseType::Unused: return "unused";
    case LicenseType::Unrestricted: return "unrestricted";
    case LicenseType::ConsoleProfileLicense: return "console_profile";
    case LicenseType::WindowsProfileLicense: return "windows_profile";
    case LicenseType::ConsoleLicense: return "console";
    case LicenseType::MediaFlags: return "media_flags";
    case LicenseType::KeyVaultPrivileges: return "keyvault_privileges";
    case LicenseType::HyperVisorFlags: return "hypervisor_flags";
    case LicenseType::UserPrivileges: return "user_privileges";
    }
    return "unknown";
}

std::string versionText(const Version &v)
{
    return std::format("{}.{}.{}.{}", v.major, v.minor, v.build, v.revision);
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

Json headerJson(const std::string &path, XContentHeader &h, uint64_t fileSize)
{
    bool complete = false;
    bool hashOk = headerHashMatches(path, h.headerSize, h.headerHash, fileSize, complete);
    Json j = {{"path", jsonText(path)},
              {"size", fileSize},
              {"magic", magicName(h.magic)},
              {"file_system", h.fileSystem == FileSystem::STFS ? "stfs" : "svod"},
              {"content_type", static_cast<unsigned>(h.contentType)},
              {"content_type_name", contentTypeName(h.contentType)},
              {"title_id", hex32(h.titleID)},
              {"media_id", hex32(h.mediaID)},
              {"version", static_cast<unsigned>(h.version)},
              {"base_version", static_cast<unsigned>(h.baseVersion)},
              {"disc_number", static_cast<unsigned>(h.discNumber)},
              {"disc_in_set", static_cast<unsigned>(h.discInSet)},
              {"header_size", static_cast<unsigned>(h.headerSize)},
              {"header_complete", complete},
              {"header_hash_ok", hashOk},
              {"profile_id", hexOf(h.profileID, 8)},
              {"console_id", hexOf(h.consoleID, 5)},
              {"data_file_count", static_cast<unsigned>(h.dataFileCount)},
              {"display_name", wideToUtf8(h.displayName)},
              {"display_description", wideToUtf8(h.displayDescription)},
              {"publisher_name", wideToUtf8(h.publisherName)},
              {"title_name", wideToUtf8(h.titleName)},
              {"installer_type", installerTypeName(h.installerType)}};
    if (h.installerType == InstallerType::TitleUpdate || h.installerType == InstallerType::SystemUpdate)
    {
        j["installer_base_version"] = versionText(h.installerBaseVersion);
        j["installer_version"] = versionText(h.installerVersion);
    }
    Json licenses = Json::array();
    for (const auto &l : h.licenseData)
    {
        if (l.type == LicenseType::Unused && l.data == 0 && l.bits == 0 && l.flags == 0)
            continue;
        const std::string data = Hex::Number(l.data, 12);
        licenses.push_back({{"type", static_cast<unsigned>(l.type)},
                            {"type_name", licenseTypeName(l.type)},
                            {"data", data},
                            {"bits", static_cast<unsigned>(l.bits)},
                            {"flags", static_cast<unsigned>(l.flags)}});
    }
    j["licenses"] = std::move(licenses);
    return j;
}

// One entry per file; a file that is not a readable package gets {"path":..., "error":...}.
int cmdHeader(const Options &opt)
{
    Json packages = Json::array();
    for (const auto &path : opt.isos)
    {
        std::string error;
        try
        {
            uint64_t size = fs::file_size(pathOf(path));
            FileIO io(path);
            XContentHeader header(&io);
            packages.push_back(headerJson(path, header, size));
            continue;
        }
        catch (const std::exception &e)
        {
            error = e.what();
        }
        while (!error.empty() && (error.back() == '\n' || error.back() == ' '))
            error.pop_back();
        packages.push_back({{"path", jsonText(path)}, {"error", jsonText(error)}});
    }
    printJson({{"packages", std::move(packages)}});
    return 0;
}

// A profile keeps its gamertag in the encrypted "Account" file inside the package.
int cmdProfile(const Options &opt)
{
    // removes the extracted file however the command ends
    struct Temporary
    {
        std::string path = Utils::GetTemporaryFileName();
        ~Temporary() { Utils::DeleteLocalFile(path); }
    } account;

    StfsPackage package(opt.isos.front());
    package.ExtractFile("Account", account.path);

    // the file does not say which kind of console encrypted it; the wrong key is refused
    std::unique_ptr<Account> data;
    try
    {
        data = std::make_unique<Account>(account.path, true, ConsoleType::Retail);
    }
    catch (const XboxInternals::Error &)
    {
        data = std::make_unique<Account>(account.path, true, ConsoleType::DevKit);
    }
    printJson({{"gamertag", wideToUtf8(data->GetGamertag())}, {"xuid", std::format("{:016X}", data->GetXUID())}});
    return 0;
}

// A XEX names its title's resource after the title ID; Xex decrypts and unpacks the image to reach it.
int cmdResource(const Options &opt)
{
    Xex xex(opt.isos.front());
    const std::string wanted = std::format("{:08X}", xex.GetTitleID());
    for (const auto &entry : xex.GetResourceFileInfo())
    {
        std::string name = entry.name.substr(0, entry.name.find('\0'));
        for (char &c : name)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (name == wanted)
        {
            xex.ExtractResource(entry.name, opt.outDir);
            return 0;
        }
    }
    std::fprintf(stderr, "resource: no resource named %s\n", wanted.c_str());
    return 2;
}

// --set Name=games|content|skip
std::string checkOverride(const std::string &value)
{
    std::string name;
    Target target;
    return parseOverride(value, name, target) ? std::string() : "expected Name=games|content|skip, got " + value;
}

void addPlanOptions(CLI::App *cmd, Options &opt, std::vector<std::string> &sets)
{
    // One value per --set, so "--set A=skip image.iso" leaves image.iso positional.
    cmd->add_option("--set", sets, "Target for a top-level entry on every disc (repeatable)")
        ->type_name("Name=games|content|skip")
        ->allow_extra_args(false)
        ->check(checkOverride);
    cmd->add_option("--prefix-len", opt.prefixLen,
                    "On-console path length in front of a planned path (FATX limit 240)");
}

}

int main(int argc, char **argv)
{
    CLI::App app{"List, plan and extract Xbox 360 disc images you dumped from your own discs.", "xbstore-cli"};
    argv = app.ensure_utf8(argv);
    app.require_subcommand(1);
    app.footer("Exit codes: 0 ok, 1 usage or I/O error, 2 plan has FATX errors (plan) / extraction refused /"
               " no such resource.");

    Options opt;
    std::vector<std::string> sets;

    CLI::App *list = app.add_subcommand("list", "Show the top-level entries of an image and where they would go");
    list->add_flag("--json", opt.json, "Print JSON");
    list->add_option("iso", opt.isos, "Disc image")->required()->expected(1);

    CLI::App *plan = app.add_subcommand("plan", "Plan an extraction and check it against the FATX limits");
    plan->add_flag("--json", opt.json, "Print JSON");
    addPlanOptions(plan, opt, sets);
    plan->add_option("iso", opt.isos, "Disc images (all discs of one game)")->required();

    CLI::App *extract = app.add_subcommand("extract", "Extract the planned files into <out>/Games and <out>/Content");
    extract->add_option("--out", opt.outDir, "Output directory")->required();
    addPlanOptions(extract, opt, sets);
    extract->add_flag("--ignore-fatx-errors", opt.ignoreFatxErrors, "Extract even if the plan violates FATX limits");
    extract->add_option("iso", opt.isos, "Disc images (all discs of one game)")->required();

    CLI::App *header = app.add_subcommand("header", "Print the XContent header of packages (needs a Botan build)");
    header->add_flag("--json", opt.json, "Print JSON (the only output format)")->required();
    header->add_option("package", opt.isos, "Packages (STFS/SVOD)")->required();

    CLI::App *profile = app.add_subcommand("profile", "Print the gamertag and XUID of a profile package");
    profile->add_flag("--json", opt.json, "Print JSON (the only output format)")->required();
    profile->add_option("package", opt.isos, "Profile package")->required()->expected(1);

    CLI::App *resource = app.add_subcommand("resource", "Write the title's resource (names and icon) of a XEX");
    resource->add_option("--out", opt.outDir, "Output file")->required();
    resource->add_option("xex", opt.isos, "default.xex")->required()->expected(1);

    try
    {
        app.parse(argc, argv);
    }
    catch (const CLI::ParseError &e)
    {
        // --help exits 0; every usage error keeps the documented exit code 1.
        return app.exit(e) == 0 ? 0 : 1;
    }

    for (const auto &value : sets)
    {
        std::string name;
        Target target;
        parseOverride(value, name, target); // validated by checkOverride
        opt.overrides[name] = target;
    }

    // An error the commands don't handle themselves is an I/O error (exit code 1), not an abort.
    try
    {
        if (*list) return cmdList(opt);
        if (*plan) return cmdPlan(opt);
        if (*extract) return cmdExtract(opt);
        if (*resource) return cmdResource(opt);
        if (*profile) return cmdProfile(opt);
        return cmdHeader(opt);
    }
    catch (const std::exception &e)
    {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
