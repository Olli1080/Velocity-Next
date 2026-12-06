#pragma once

#include <XboxInternals/Types.h>

#include <algorithm>
#include <cstring>
#include <iostream>


#include <XboxInternals/Export.h>

namespace XboxInternals
{

class XBOXINTERNALS_EXPORT XeCrypt
{
public:
    static void BnQw_SwapDwQwLeBe(u8 *data, u32 length);

    static bool Pkcs1Verify(u8 *pbMessage, u32 cbMessage, u8 *pbSignature, u32 cbSignature,
            u64 publicExponent, u8 *modulus);

    // copied from wikibooks.org
    template<typename iter>
    static void InsertionSort(iter first, iter last)
    {
        if (first == last)
            return;

        iter min = first;
        for(iter i = first + 1; i < last; ++i)
            if (*i < *min)
                min = i;

        std::iter_swap(first, min);
        while(++first < last)
            for(iter j = first; *j < *(j - 1); --j)
                std::iter_swap( (j - 1), j );
    }
};

} // namespace XboxInternals
