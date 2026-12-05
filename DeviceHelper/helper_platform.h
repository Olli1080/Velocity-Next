// Platform side of the privileged device helper. main.cpp speaks the protocol
// and keeps the open handles; helper_windows.cpp (named pipe, raw disk handles)
// and helper_posix.cpp (Unix socket, block device descriptors) implement the
// functions declared here, each guarded so only one of them compiles.
#pragma once

#include "protocol.h"

#include <cstddef>
#include <cstdint>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#endif

namespace velocity::helper::server
{
    namespace vh = velocity::helper;

    inline constexpr uint32_t kSectorFallback = 512;
    inline constexpr size_t kMaxIoChunk = 1024 * 1024;
    inline constexpr int kConnectTimeoutSeconds = 30;

    struct Device
    {
        uint64_t size = 0;
        bool writable = false;
#if defined(_WIN32)
        HANDLE handle = INVALID_HANDLE_VALUE;
        uint32_t sectorSize = kSectorFallback;
#else
        int fd = -1;
#endif
    };

    bool open_device(const std::string &path, bool wantWritable, Device &device,
                     vh::ErrorCode &code, std::string &message);
    void close_device(Device &device);
    bool read_device(Device &device, uint64_t position, uint8_t *out, size_t length,
                     size_t &done, vh::ErrorCode &code, std::string &message);
    bool write_device(Device &device, uint64_t position, const uint8_t *data, size_t length,
                      size_t &done, vh::ErrorCode &code, std::string &message);

    // Serves one connected client until it disconnects (main.cpp).
    void handle_connection(vh::StreamHandle stream);
    void close_all_devices();

    // Parses the command line, waits for the expected client and serves it.
    int run(int argc, char **argv);
} // namespace velocity::helper::server
