// Avatar asset (STRB) with every block's data, and the same bytes as a YTGR file.
#include "common.h"

#include <XboxInternals/AvatarAsset/AvatarAsset.h>
#include <XboxInternals/AvatarAsset/Ytgr.h>

using namespace XboxInternals;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    Run([&] {
        AvatarAsset asset(MemFile(data, size, "strb"));
        (void)asset.GetAssetMetadata();
        (void)asset.GetCustomColorTable();
        (void)asset.GetAnimation();
        for (STRBBlock &block : asset.blocks)
            asset.ReadBlockData(&block);
    });
    Run([&] {
        Ytgr ytgr(MemFile(data, size, "ytgr"));
    });
    return 0;
}
