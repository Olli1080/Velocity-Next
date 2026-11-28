// xbstore-cli: list, plan and extract Xbox 360 disc images you dumped from your own discs.
//
//   xbstore-cli list    [--json] <iso>
//   xbstore-cli plan    [--json] [options] <iso>...
//   xbstore-cli extract --out <dir> [options] <iso>...
//
// options: --set <TopLevelName>=games|content|skip   (applies to every disc; repeatable)
//          --prefix-len <n>   on-console path length in front of a planned path (FATX limit 240)
//          --ignore-fatx-errors   extract even if the plan violates FATX limits
//
// Exit codes: 0 ok, 1 usage or I/O error, 2 plan has FATX errors (plan) / extraction refused.

#include "discextractplan.h"

#include <XboxInternals/Disc/ISO.h>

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
        "  xbstore-cli extract --out <dir> [--set ...] [--prefix-len N] [--ignore-fatx-errors] <iso>...\n");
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
    usage();
    return 1;
}
