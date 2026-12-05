#pragma once

// Planning logic for the disc extract wizard: decides which files of one or more
// discs go to the Games folder, which to the Content folder, and which are skipped.
// Deliberately free of Qt so it can be exercised from a small test harness.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <XboxInternals/Iso/IsoDefinitions.h>

namespace DiscExtract
{

enum class Target
{
    Games,
    Content,
    Skip
};

// Description: one top-level entry (file or folder) of a disc with its aggregated size
struct TopLevelEntry
{
    std::string name;
    bool isDirectory = false;
    uint64_t fileCount = 0;
    uint64_t totalSize = 0;
};

// Description: one file to extract; relPath is relative to the target's root folder
// and always uses '/' separators
struct PlannedFile
{
    size_t discIndex = 0;
    XboxInternals::Iso::IsoEntry entry;
    Target target = Target::Games;
    std::string relPath;
};

struct Plan
{
    std::vector<PlannedFile> files;
    // Entries dropped because their path would leave the target folder (e.g. "..")
    std::vector<std::string> rejected;
    // Files present on more than one disc for the same target path (later disc wins)
    size_t collisions = 0;
    uint64_t gamesBytes = 0;
    uint64_t contentBytes = 0;
};

// Description: name of the top-level folder whose content belongs on the HDD's Content
// folder instead of the Games folder
inline constexpr const char *kContentFolder = "Content";
inline constexpr const char *kSystemUpdateFolder = "$SystemUpdate";

// Description: default target for a top-level entry: "Content" -> Content,
// "$SystemUpdate" -> Skip (when skipSystemUpdate), everything else -> Games
Target classifyTopLevel(const std::string &name, bool skipSystemUpdate);

// Description: aggregate the flat entry list of a disc (IsoImage::listEntries) into its
// top-level entries, in the order they first appear
std::vector<TopLevelEntry> summarizeTopLevel(const std::vector<XboxInternals::Iso::IsoEntry> &entries);

// Description: true if the text is well-formed UTF-8 (no overlong forms, surrogates or code
// points above U+10FFFF)
bool isValidUtf8(const std::string &text);

// Description: true if the path is valid UTF-8 and a plain relative path without empty, "." or
// ".." components, drive letters or backslashes. XboxInternals extracts only UTF-8 paths
// (Utils::Utf8ToPath), so a name in another encoding is rejected here instead of failing
// halfway through an extraction.
bool isSafeRelativePath(const std::string &path);

// Description: FATX limits from the Free60 wiki (https://free60.org/System-Software/Systems/FATX/):
// file name 42 characters, path 240 characters, file size below 4 GB, 4096 entries per
// directory. The wiki lists only the characters seen in names on real disk images, so a name
// outside that set is reported as a warning, not an error.
struct FatxLimits
{
    size_t maxNameLength = 42;
    size_t maxPathLength = 240;
    uint64_t maxFileSize = 0xFFFFFFFFull;
    size_t maxEntriesPerDirectory = 4096;
    // Length of the on-console path in front of a planned relPath (e.g. the game's own folder
    // below the Games folder); counted against maxPathLength
    size_t pathPrefixLength = 0;
};

enum class FatxSeverity
{
    Warning,
    Error
};

struct FatxViolation
{
    FatxSeverity severity = FatxSeverity::Error;
    Target target = Target::Games;
    std::string path;   // offending file, directory or component path (relative to the target root)
    std::string reason;
};

// Description: check every planned file against the FATX limits. Never changes the plan: names
// are reported, not shortened. Each offending path/reason pair is reported once.
std::vector<FatxViolation> validateFatx(const Plan &plan, const FatxLimits &limits = {});

// Description: true if any violation has Error severity
bool hasFatxErrors(const std::vector<FatxViolation> &violations);

// Description: build the extraction plan. discs[i] is the entry list of disc i and
// targets[i] maps each of its top-level names to a target (missing names use
// classifyTopLevel(name, true)). Files of later discs replace files of earlier discs
// that map to the same target path (compared case-insensitively).
Plan buildPlan(const std::vector<std::vector<XboxInternals::Iso::IsoEntry>> &discs,
               const std::vector<std::map<std::string, Target>> &targets);

}
