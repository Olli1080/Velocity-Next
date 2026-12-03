// Minimal self-contained tests for DiscExtract planning and FATX validation (no Qt, no Botan).
#include "discextractplan.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace DiscExtract;
using XboxInternals::Iso::IsoEntry;
using XboxInternals::Iso::IsoEntryType;

static int failures = 0;

#define CHECK(cond)                                                                  \
    do                                                                               \
    {                                                                                \
        if (!(cond))                                                                 \
        {                                                                            \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);              \
            failures++;                                                              \
        }                                                                            \
    } while (0)

static IsoEntry file(const std::string &path, uint64_t size = 100)
{
    IsoEntry e;
    e.path = path;
    e.name = path.substr(path.find_last_of('/') == std::string::npos ? 0 : path.find_last_of('/') + 1);
    e.type = IsoEntryType::File;
    e.size = size;
    return e;
}

static bool hasReason(const std::vector<FatxViolation> &v, const std::string &needle)
{
    for (const auto &x : v)
        if (x.reason.find(needle) != std::string::npos)
            return true;
    return false;
}

static void testClassifyAndSafePath()
{
    CHECK(classifyTopLevel("Content", true) == Target::Content);
    CHECK(classifyTopLevel("content", true) == Target::Content);
    CHECK(classifyTopLevel("$SystemUpdate", true) == Target::Skip);
    CHECK(classifyTopLevel("$SystemUpdate", false) == Target::Games);
    CHECK(classifyTopLevel("default.xex", true) == Target::Games);

    CHECK(isSafeRelativePath("a/b.txt"));
    CHECK(!isSafeRelativePath("../a"));
    CHECK(!isSafeRelativePath("a//b"));
    CHECK(!isSafeRelativePath("/a"));
    CHECK(!isSafeRelativePath("a\\b"));
    CHECK(!isSafeRelativePath("C:/a"));
}

static void testBuildPlanSplitAndMerge()
{
    std::vector<std::vector<IsoEntry>> discs = {
        {file("default.xex", 10), file("Content/0000000000000000/ABCD1234/00000002/data", 20),
         file("$SystemUpdate/su.bin", 5), file("media/a.bik", 30)},
        {file("media/A.BIK", 40)}};
    Plan plan = buildPlan(discs, {});
    CHECK(plan.collisions == 1);
    CHECK(plan.files.size() == 3);
    CHECK(plan.gamesBytes == 10 + 40);
    CHECK(plan.contentBytes == 20);
    bool contentPrefixStripped = false;
    for (const auto &f : plan.files)
        if (f.target == Target::Content && f.relPath == "0000000000000000/ABCD1234/00000002/data")
            contentPrefixStripped = true;
    CHECK(contentPrefixStripped);
}

static void testRejectsTraversal()
{
    Plan plan = buildPlan({{file("../evil.txt"), file("ok.txt")}}, {});
    CHECK(plan.rejected.size() == 1);
    CHECK(plan.files.size() == 1);
}

static void testFatxCleanPlan()
{
    Plan plan = buildPlan({{file("default.xex"), file("media/movie_01.bik")}}, {});
    auto v = validateFatx(plan);
    CHECK(v.empty());
    CHECK(!hasFatxErrors(v));
}

static void testFatxNameLength()
{
    std::string ok(42, 'a');
    std::string bad(43, 'a');
    Plan plan = buildPlan({{file("dir/" + ok), file("dir/" + bad)}}, {});
    auto v = validateFatx(plan);
    CHECK(hasFatxErrors(v));
    CHECK(v.size() == 1);
    CHECK(hasReason(v, "43 characters"));
}

static void testFatxPathLengthAndPrefix()
{
    std::string path = "a/" + std::string(100, 'b') + "/" + std::string(100, 'c');  // 203 chars
    Plan plan = buildPlan({{file(path)}}, {});
    CHECK(path.size() == 203);
    CHECK(!hasReason(validateFatx(plan), "path is"));
    FatxLimits limits;
    limits.pathPrefixLength = 40;  // 243 > 240
    CHECK(hasReason(validateFatx(plan, limits), "path is 243"));
}

static void testFatxFileSize()
{
    Plan plan = buildPlan({{file("ok.bin", 0xFFFFFFFFull), file("big.bin", 0x100000000ull)}}, {});
    auto v = validateFatx(plan);
    CHECK(v.size() == 1);
    CHECK(v[0].path == "big.bin");
}

static void testFatxEntriesPerDirectory()
{
    std::vector<IsoEntry> entries;
    for (int i = 0; i < 4096; i++)
        entries.push_back(file("tex/f" + std::to_string(i) + ".dds"));
    Plan plan = buildPlan({entries}, {});
    CHECK(validateFatx(plan).empty());

    entries.push_back(file("tex/extra.dds"));
    plan = buildPlan({entries}, {});
    auto v = validateFatx(plan);
    CHECK(hasFatxErrors(v));
    CHECK(hasReason(v, "4097 entries"));

    // Directories count as entries too; names that differ only by case are one entry
    std::vector<IsoEntry> mixed;
    for (int i = 0; i < 4095; i++)
        mixed.push_back(file("d/f" + std::to_string(i)));
    mixed.push_back(file("d/sub/x"));
    mixed.push_back(file("d/F0"));  // collides with f0, replaced later, not counted twice
    CHECK(validateFatx(buildPlan({mixed}, {})).empty());
}

static void testFatxCharactersAreWarnings()
{
    // FATX's symbols, as found on real discs (dem_F-16C..., farm@tpd.spk), give no warning
    Plan allowed = buildPlan({{file("a-b.txt"), file("farm@tpd.spk"), file("x (1) [2] {3}.bin"),
                               file("!#$%&'^_`~.dat"), file("plain.txt")}}, {});
    CHECK(validateFatx(allowed).empty());

    Plan plan = buildPlan({{file("a+b.txt"), file("a,b;c=d.txt"), file("caf\xC3\xA9.txt"), file("plain.txt")}}, {});
    auto v = validateFatx(plan);
    CHECK(v.size() == 3);
    CHECK(!hasFatxErrors(v));
    for (const auto &x : v)
        CHECK(x.severity == FatxSeverity::Warning);
    CHECK(hasReason(v, "outside the FATX character set"));
}

static void testFatxDeduplicatesReports()
{
    std::string longDir(50, 'd');
    Plan plan = buildPlan({{file(longDir + "/a"), file(longDir + "/b"), file(longDir + "/c")}}, {});
    auto v = validateFatx(plan);
    CHECK(v.size() == 1);
}

int main()
{
    testClassifyAndSafePath();
    testBuildPlanSplitAndMerge();
    testRejectsTraversal();
    testFatxCleanPlan();
    testFatxNameLength();
    testFatxPathLengthAndPrefix();
    testFatxFileSize();
    testFatxEntriesPerDirectory();
    testFatxCharactersAreWarnings();
    testFatxDeduplicatesReports();

    if (failures == 0)
        std::printf("all tests passed\n");
    return failures == 0 ? 0 : 1;
}
