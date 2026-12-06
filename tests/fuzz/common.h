#pragma once

// Shared by the libFuzzer targets that go through XboxInternals' file parsers.

#include <XboxInternals/Error.h>
#include <XboxInternals/IO/FileIO.h>

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <new>
#include <string>

// Every input is a file the user might open, so every error must be a C++
// exception, never a crash. Exceptions are swallowed, except std::bad_alloc: a
// few bytes of input asking for gigabytes is a finding too, so it is reported
// (libFuzzer's -rss_limit_mb / -malloc_limit_mb catch the allocation itself).
template <typename F>
int Run(F &&f)
{
    try
    {
        f();
    }
    catch (const std::bad_alloc &)
    {
        std::fprintf(stderr, "bad_alloc\n");
        std::abort();
    }
    catch (const std::exception &)
    {
    }
    return 0;
}

// Parsers that take a FileIO path read the input from memory: a "mem:" path
// names a buffer in FuzzMemoryFiles() (see XboxInternals/src/IO/FuzzMemoryFile.h,
// built with BUILD_FUZZERS), so an input does not cost a file write.
inline std::string MemFile(const std::uint8_t *data, std::size_t size, const char *tag)
{
    const std::string path = std::string("mem:") + tag;
    XboxInternals::FuzzMemoryFiles()[path].assign(reinterpret_cast<const char *>(data), size);
    return path;
}
