// Helpers shared by the XboxInternals tests (xbi_tests).
//
// The tests are corpus-free: they drive the library with synthetic data and
// assert on invariants (round-trips, bounds rejection, "must throw"), never
// on values parsed from a real image. Anything that needs a real image
// belongs in the out-of-tree harness under tests/ at the work folder root.
#pragma once

#include <XboxInternals/Error.h>
#include <XboxInternals/Types.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// CHECK(condition, what): non-fatal; a failed check is reported at the caller's
// line with its description and the test keeps going. The arguments are passed
// on to a function rather than split by the preprocessor, so a condition may
// contain unparenthesised commas (std::vector<u32>{1, 5}).
#define CHECK(...) ::XbiTest::Check(__FILE__, __LINE__, __VA_ARGS__)

namespace XbiTest
{
inline void Check(const char *file, int line, bool condition, const char *what)
{
    if (!condition)
        ADD_FAILURE_AT(file, line) << what;
}

// Scratch file in the system temp directory. Names are unique per test, so
// ctest can run the cases in parallel.
inline std::filesystem::path TempPath(const std::string &name)
{
    return std::filesystem::temp_directory_path() / ("xbi_tests_" + name);
}

template <typename Fn>
inline bool throws(Fn &&fn)
{
    try
    {
        fn();
    }
    catch (const XboxInternals::Error &)
    {
        return true;
    }
    catch (const std::exception &)
    {
        return true;
    }
    catch (...)
    {
        return true;
    }
    return false;
}

inline void putBE16(std::vector<u8> &data, std::size_t offset, u16 value)
{
    data[offset] = static_cast<u8>(value >> 8);
    data[offset + 1] = static_cast<u8>(value);
}

inline void putBE32(std::vector<u8> &buffer, std::size_t offset, std::uint32_t value)
{
    buffer[offset] = static_cast<u8>(value >> 24);
    buffer[offset + 1] = static_cast<u8>(value >> 16);
    buffer[offset + 2] = static_cast<u8>(value >> 8);
    buffer[offset + 3] = static_cast<u8>(value);
}

inline void putLE32(std::vector<u8> &data, std::size_t offset, u32 value)
{
    data[offset] = static_cast<u8>(value);
    data[offset + 1] = static_cast<u8>(value >> 8);
    data[offset + 2] = static_cast<u8>(value >> 16);
    data[offset + 3] = static_cast<u8>(value >> 24);
}

inline void putBE64(std::vector<u8> &data, std::size_t offset, u64 value)
{
    for (int i = 0; i < 8; ++i)
        data[offset + i] = static_cast<u8>(value >> (56 - i * 8));
}

inline bool writeTestFile(const std::filesystem::path &path, const std::vector<u8> &data)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file)
        return false;
    file.write(reinterpret_cast<const char *>(data.data()),
               static_cast<std::streamsize>(data.size()));
    return file.good();
}

} // namespace XbiTest
