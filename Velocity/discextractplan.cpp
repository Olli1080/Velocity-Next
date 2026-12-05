#include "discextractplan.h"

#include <XboxInternals/AsciiCase.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <unordered_map>

using namespace XboxInternals;

namespace DiscExtract
{

namespace
{

std::string toLower(std::string text)
{
    return AsciiCase::ToLower(std::move(text));
}

std::string firstComponent(const std::string &path)
{
    size_t slash = path.find('/');
    return slash == std::string::npos ? path : path.substr(0, slash);
}

}

Target classifyTopLevel(const std::string &name, bool skipSystemUpdate)
{
    std::string lower = toLower(name);
    if (lower == toLower(kContentFolder))
        return Target::Content;
    if (skipSystemUpdate && lower == toLower(kSystemUpdateFolder))
        return Target::Skip;
    return Target::Games;
}

std::vector<TopLevelEntry> summarizeTopLevel(const std::vector<XboxInternals::Iso::IsoEntry> &entries)
{
    std::vector<TopLevelEntry> result;
    std::unordered_map<std::string, size_t> indexByName;

    for (const auto &entry : entries)
    {
        std::string top = firstComponent(entry.path);
        auto it = indexByName.find(top);
        if (it == indexByName.end())
        {
            TopLevelEntry node;
            node.name = top;
            node.isDirectory = entry.path.find('/') != std::string::npos ||
                               entry.type == XboxInternals::Iso::IsoEntryType::Directory;
            it = indexByName.emplace(top, result.size()).first;
            result.push_back(node);
        }

        TopLevelEntry &node = result[it->second];
        if (entry.type == XboxInternals::Iso::IsoEntryType::File)
        {
            node.fileCount++;
            node.totalSize += entry.size;
        }
    }

    return result;
}

bool isValidUtf8(const std::string &text)
{
    size_t i = 0;
    while (i < text.size())
    {
        const auto lead = static_cast<unsigned char>(text[i]);
        size_t extra;
        char32_t codePoint;
        if (lead < 0x80)
        {
            ++i;
            continue;
        }
        if (lead >= 0xC2 && lead <= 0xDF)
        {
            extra = 1;
            codePoint = lead & 0x1Fu;
        }
        else if (lead >= 0xE0 && lead <= 0xEF)
        {
            extra = 2;
            codePoint = lead & 0x0Fu;
        }
        else if (lead >= 0xF0 && lead <= 0xF4)
        {
            extra = 3;
            codePoint = lead & 0x07u;
        }
        else
            return false; // continuation byte, overlong two-byte lead (C0, C1) or above F4

        if (text.size() - i <= extra)
            return false;
        for (size_t k = 1; k <= extra; ++k)
        {
            const auto next = static_cast<unsigned char>(text[i + k]);
            if ((next & 0xC0) != 0x80)
                return false;
            codePoint = (codePoint << 6) | (next & 0x3Fu);
        }

        // overlong three- and four-byte forms, surrogates, beyond U+10FFFF
        if ((extra == 2 && codePoint < 0x800) || (extra == 3 && codePoint < 0x10000) ||
                (codePoint >= 0xD800 && codePoint <= 0xDFFF) || codePoint > 0x10FFFF)
            return false;
        i += extra + 1;
    }
    return true;
}

bool isSafeRelativePath(const std::string &path)
{
    if (path.empty() || path.front() == '/' || !isValidUtf8(path))
        return false;
    if (path.find('\\') != std::string::npos || path.find(':') != std::string::npos)
        return false;

    size_t start = 0;
    while (start <= path.size())
    {
        size_t end = path.find('/', start);
        std::string part = path.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (part.empty() || part == "." || part == "..")
            return false;
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return true;
}

namespace
{

// Characters FATX file names may hold (free60 / xboxdevwiki FATX documentation): ASCII letters and digits,
// space and !#$%&'()-.@[]^_`{}~. Anything else (e.g. + , ; = or non-ASCII) is only a warning.
bool isKnownFatxCharacter(unsigned char c)
{
    static const std::string symbols = " !#$%&'()-.@[]^_`{}~";
    return (c < 0x80 && std::isalnum(c)) || (c != 0 && symbols.find(static_cast<char>(c)) != std::string::npos);
}

}

std::vector<FatxViolation> validateFatx(const Plan &plan, const FatxLimits &limits)
{
    std::vector<FatxViolation> result;
    std::set<std::string> reported;
    // "<target>|<lower-case directory path>" -> lower-case names of its direct children
    std::map<std::string, std::set<std::string>> children;
    std::map<std::string, std::string> directoryPath;

    auto report = [&](FatxSeverity severity, Target target, const std::string &path, const std::string &reason)
    {
        std::string key = std::string(target == Target::Games ? "g|" : "c|") + path + "|" + reason;
        if (reported.insert(key).second)
            result.push_back({severity, target, path, reason});
    };

    for (const auto &file : plan.files)
    {
        const std::string targetKey = file.target == Target::Games ? "g|" : "c|";

        if (limits.pathPrefixLength + file.relPath.size() > limits.maxPathLength)
            report(FatxSeverity::Error, file.target, file.relPath,
                   "path is " + std::to_string(limits.pathPrefixLength + file.relPath.size()) +
                       " characters, limit " + std::to_string(limits.maxPathLength));

        if (file.entry.size > limits.maxFileSize)
            report(FatxSeverity::Error, file.target, file.relPath,
                   "file is " + std::to_string(file.entry.size) + " bytes, limit " +
                       std::to_string(limits.maxFileSize));

        std::string dir;
        size_t start = 0;
        while (start <= file.relPath.size())
        {
            size_t end = file.relPath.find('/', start);
            std::string part = file.relPath.substr(start, end == std::string::npos ? std::string::npos : end - start);
            std::string current = dir.empty() ? part : dir + "/" + part;

            if (part.size() > limits.maxNameLength)
                report(FatxSeverity::Error, file.target, current,
                       "name is " + std::to_string(part.size()) + " characters, limit " +
                           std::to_string(limits.maxNameLength));

            bool unusual = false;
            for (unsigned char c : part)
                if (!isKnownFatxCharacter(c))
                    unusual = true;
            if (unusual)
                report(FatxSeverity::Warning, file.target, current,
                       "name has characters outside the FATX character set");

            std::string dirKey = targetKey + toLower(dir);
            children[dirKey].insert(toLower(part));
            directoryPath.emplace(dirKey, dir);

            if (end == std::string::npos)
                break;
            dir = current;
            start = end + 1;
        }
    }

    for (const auto &[key, names] : children)
    {
        if (names.size() > limits.maxEntriesPerDirectory)
        {
            Target target = key.front() == 'g' ? Target::Games : Target::Content;
            std::string dir = directoryPath[key];
            report(FatxSeverity::Error, target, dir.empty() ? std::string(".") : dir,
                   "directory has " + std::to_string(names.size()) + " entries, limit " +
                       std::to_string(limits.maxEntriesPerDirectory));
        }
    }

    return result;
}

bool hasFatxErrors(const std::vector<FatxViolation> &violations)
{
    return std::any_of(violations.begin(), violations.end(),
                       [](const FatxViolation &v) { return v.severity == FatxSeverity::Error; });
}

Plan buildPlan(const std::vector<std::vector<XboxInternals::Iso::IsoEntry>> &discs,
               const std::vector<std::map<std::string, Target>> &targets)
{
    Plan plan;
    // "<target>|<lower-case relPath>" -> index into plan.files
    std::unordered_map<std::string, size_t> indexByKey;
    const std::string contentPrefix = toLower(kContentFolder) + "/";

    for (size_t d = 0; d < discs.size(); d++)
    {
        for (const auto &entry : discs[d])
        {
            if (entry.type != XboxInternals::Iso::IsoEntryType::File)
                continue;

            std::string top = firstComponent(entry.path);
            Target target = classifyTopLevel(top, true);
            if (d < targets.size())
            {
                auto it = targets[d].find(top);
                if (it != targets[d].end())
                    target = it->second;
            }
            if (target == Target::Skip)
                continue;

            std::string relPath = entry.path;
            // The ISO's "Content" folder stands for the HDD's Content folder itself, so the
            // user picks that folder as the destination and the prefix is not repeated.
            if (target == Target::Content && toLower(relPath).rfind(contentPrefix, 0) == 0)
                relPath = relPath.substr(contentPrefix.size());

            if (!isSafeRelativePath(relPath))
            {
                plan.rejected.push_back(entry.path);
                continue;
            }

            PlannedFile file;
            file.discIndex = d;
            file.entry = entry;
            file.target = target;
            file.relPath = relPath;

            std::string key = std::string(target == Target::Games ? "g|" : "c|") + toLower(relPath);
            auto found = indexByKey.find(key);
            if (found != indexByKey.end())
            {
                plan.collisions++;
                plan.files[found->second] = file;
            }
            else
            {
                indexByKey.emplace(key, plan.files.size());
                plan.files.push_back(file);
            }
        }
    }

    for (const auto &file : plan.files)
    {
        if (file.target == Target::Games)
            plan.gamesBytes += file.entry.size;
        else
            plan.contentBytes += file.entry.size;
    }

    return plan;
}

}
