#pragma once

// Fuzz builds only (XBOXINTERNALS_FUZZ_MEMFILES, set by BUILD_FUZZERS).
//
// A FileIO path starting with "mem:" is a file in memory, registered in
// FuzzMemoryFiles(). The parsers that take a path (GPD, STFS, FATX, avatar
// assets) can then be fuzzed without writing a file per input, which is
// roughly twenty times faster, and the write paths can be fuzzed with a
// package or image that is opened again afterwards.

#ifndef XBOXINTERNALS_FUZZ_MEMFILES
#error "FuzzMemoryFile.h is only for fuzz builds"
#endif

#include <XboxInternals/IO/FileIO.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <ios>
#include <iostream>
#include <map>
#include <streambuf>
#include <string>

namespace XboxInternals
{

namespace fuzz_detail
{

// A file in memory with one position for reading and writing, like a filebuf.
// Unlike a stringbuf it can seek past the end; a write there fills the gap
// with zeros, as a file does.
class MemBuf : public std::streambuf
{
public:
    explicit MemBuf(std::string initial) : data(std::move(initial)) {}
    std::string data;

protected:
    pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode) override
    {
        const off_type base = dir == std::ios_base::beg ? 0 :
                dir == std::ios_base::cur ? static_cast<off_type>(pos) : static_cast<off_type>(data.size());
        if (base + off < 0)
            return pos_type(off_type(-1));
        pos = static_cast<size_t>(base + off);
        return pos_type(static_cast<off_type>(pos));
    }
    pos_type seekpos(pos_type p, std::ios_base::openmode which) override
    {
        return seekoff(off_type(p), std::ios_base::beg, which);
    }
    std::streamsize showmanyc() override
    {
        return pos < data.size() ? static_cast<std::streamsize>(data.size() - pos) : -1;
    }
    std::streamsize xsgetn(char *s, std::streamsize n) override
    {
        const size_t count = pos < data.size() ? std::min(static_cast<size_t>(n), data.size() - pos) : 0;
        if (count != 0)
            std::memcpy(s, data.data() + pos, count);
        pos += count;
        return static_cast<std::streamsize>(count);
    }
    int_type underflow() override
    {
        return pos < data.size() ? traits_type::to_int_type(data[pos]) : traits_type::eof();
    }
    int_type uflow() override
    {
        return pos < data.size() ? traits_type::to_int_type(data[pos++]) : traits_type::eof();
    }
    std::streamsize xsputn(const char *s, std::streamsize n) override
    {
        if (n <= 0)
            return 0;
        if (pos + static_cast<size_t>(n) > data.size())
            data.resize(pos + static_cast<size_t>(n), '\0');
        std::memcpy(data.data() + pos, s, static_cast<size_t>(n));
        pos += static_cast<size_t>(n);
        return n;
    }
    int_type overflow(int_type c) override
    {
        if (traits_type::eq_int_type(c, traits_type::eof()))
            return traits_type::not_eof(c);
        const char ch = traits_type::to_char_type(c);
        xsputn(&ch, 1);
        return c;
    }

private:
    size_t pos = 0;
};

class MemStream : public std::iostream
{
public:
    explicit MemStream(std::string data) : std::iostream(nullptr), buf(std::move(data)) { rdbuf(&buf); }
    const std::string &str() const { return buf.data; }

private:
    MemBuf buf;
};

} // namespace fuzz_detail

inline bool StreamIsOpen(std::iostream *s)
{
    if (auto *f = dynamic_cast<std::fstream *>(s))
        return f->is_open();
    return s != nullptr;
}

inline void StreamClose(std::iostream *s)
{
    if (auto *f = dynamic_cast<std::fstream *>(s))
        f->close();
}

// A memory file keeps what was written, so it can be opened again.
inline void SaveMemoryFile(const std::string &path, std::iostream *s)
{
    if (auto *m = dynamic_cast<fuzz_detail::MemStream *>(s))
        FuzzMemoryFiles()[path] = m->str();
}

} // namespace XboxInternals
