#include "discextractplan.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace DiscExtract
{

namespace
{

std::string toLower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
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

bool isSafeRelativePath(const std::string &path)
{
    if (path.empty() || path.front() == '/')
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
