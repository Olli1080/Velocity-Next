// Windows side of the device helper: raw disk handles and the named pipe.
// The whole file is Windows only; helper_posix.cpp is its counterpart.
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

#include "helper_platform.h"
#include "device_validation.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <thread>
#include <vector>

#include <sddl.h>
#include <winioctl.h>

namespace velocity::helper::server
{
namespace
{
    std::wstring utf8_to_wide(const std::string &text)
    {
        if (text.empty())
            return {};

        const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(),
                                               static_cast<int>(text.size()), nullptr, 0);
        if (length <= 0)
            return {};

        std::wstring wide(static_cast<size_t>(length), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                            wide.data(), length);
        return wide;
    }

    std::string windows_error_text(DWORD error)
    {
        char *buffer = nullptr;
        const DWORD length = FormatMessageA(
                FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                        FORMAT_MESSAGE_IGNORE_INSERTS,
                nullptr, error, 0, reinterpret_cast<char *>(&buffer), 0, nullptr);

        std::string text = length > 0 ? std::string(buffer, length)
                                      : "windows error " + std::to_string(error);
        if (buffer)
            LocalFree(buffer);

        while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' '))
            text.pop_back();
        return text;
    }

    vh::ErrorCode map_windows_error(DWORD error)
    {
        switch (error)
        {
        case ERROR_ACCESS_DENIED:
        case ERROR_PRIVILEGE_NOT_HELD:
            return vh::ErrorCode::AccessDenied;
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_DRIVE:
            return vh::ErrorCode::NotFound;
        case ERROR_WRITE_PROTECT:
            return vh::ErrorCode::AccessDenied;
        default:
            return vh::ErrorCode::IoError;
        }
    }

    bool read_aligned(HANDLE handle, uint64_t start, size_t length, std::vector<uint8_t> &buffer)
    {
        buffer.assign(length, 0);

        LARGE_INTEGER position {};
        position.QuadPart = static_cast<LONGLONG>(start);
        if (!SetFilePointerEx(handle, position, nullptr, FILE_BEGIN))
            return false;

        size_t done = 0;
        while (done < length)
        {
            const DWORD chunk = static_cast<DWORD>(std::min<size_t>(length - done, kMaxIoChunk));
            DWORD count = 0;
            if (!ReadFile(handle, buffer.data() + done, chunk, &count, nullptr) || count == 0)
                return false;
            done += count;
        }
        return true;
    }

    constexpr uint64_t kFatxDataOffset = 0x130EB0000ULL;

    bool is_removable_bus(HANDLE handle)
    {
        std::vector<unsigned char> buffer(1024);
        STORAGE_PROPERTY_QUERY query {};
        query.PropertyId = StorageDeviceProperty;
        query.QueryType = PropertyStandardQuery;

        DWORD returned = 0;
        if (!DeviceIoControl(handle, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query),
                             buffer.data(), static_cast<DWORD>(buffer.size()), &returned, nullptr) ||
            returned < sizeof(STORAGE_DEVICE_DESCRIPTOR))
            return false;

        const auto *descriptor = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR *>(buffer.data());
        return descriptor->RemovableMedia || descriptor->BusType == BusTypeUsb;
    }

    bool validate_device_content(HANDLE handle, DWORD sectorSize, bool removable,
                                 std::string &reason)
    {
        if (sectorSize < 512)
            sectorSize = 512;

        std::vector<uint8_t> buffer;
        if (read_aligned(handle, kFatxDataOffset, sectorSize, buffer) &&
            vh::IsFatxSuperblock(buffer.data(), buffer.size()))
            return true;

        if (removable && read_aligned(handle, 0, sectorSize, buffer))
        {
            if (vh::IsGptProtectiveMbr(buffer.data(), buffer.size()))
                return false; // The Xbox 360 only mounts MBR volumes.
            if (vh::IsFatBootSector(buffer.data(), buffer.size()))
                return true;

            // MBR: check the first FAT partition's boot sector.
            if (buffer.size() >= 512 && buffer[510] == 0x55 && buffer[511] == 0xAA)
            {
                for (int i = 0; i < 4; ++i)
                {
                    const size_t entry = 0x1BE + (i * 16);
                    if (buffer[entry + 4] == 0)
                        continue;
                    if (buffer[entry + 4] == 0xEE)
                        return false; // GPT protective MBR.

                    const uint64_t start = static_cast<uint64_t>(buffer[entry + 8]) |
                                           (static_cast<uint64_t>(buffer[entry + 9]) << 8) |
                                           (static_cast<uint64_t>(buffer[entry + 10]) << 16) |
                                           (static_cast<uint64_t>(buffer[entry + 11]) << 24);
                    std::vector<uint8_t> boot;
                    if (read_aligned(handle, start * 512, sectorSize, boot) &&
                        vh::IsFatBootSector(boot.data(), boot.size()))
                        return true;
                }
            }
        }

        reason = removable ? "not an Xbox FATX/FAT32 drive" : "not an Xbox FATX drive";
        return false;
    }

    enum class DiskCompare
    {
        Same,
        Different,
        Error
    };

    DiskCompare compare_system_disk(const wchar_t *root,
                                    const STORAGE_DEVICE_NUMBER &candidate, std::string &reason)
    {
        std::wstring volume = L"\\\\.\\";
        volume.append(root, 2);

        HANDLE system = CreateFileW(volume.c_str(), 0,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
        if (system == INVALID_HANDLE_VALUE)
            system = CreateFileW(volume.c_str(), FILE_READ_ATTRIBUTES,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                 OPEN_EXISTING, 0, nullptr);
        if (system == INVALID_HANDLE_VALUE)
        {
            reason = "could not open the system volume";
            return DiskCompare::Error;
        }

        STORAGE_DEVICE_NUMBER systemNumber {};
        DWORD returned = 0;
        const BOOL queried = DeviceIoControl(system, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0,
                                             &systemNumber, sizeof(systemNumber), &returned, nullptr);
        if (!queried || returned < sizeof(systemNumber))
        {
            // Dynamic disks and Storage Spaces can refuse the legacy device
            // number; fall back to the volume extent list so a valid system
            // disk does not reject every candidate.
            std::vector<unsigned char> buffer(sizeof(VOLUME_DISK_EXTENTS) +
                                              sizeof(DISK_EXTENT) * 32);
            returned = 0;
            if (DeviceIoControl(system, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0,
                                buffer.data(), static_cast<DWORD>(buffer.size()), &returned,
                                nullptr))
            {
                auto *extents = reinterpret_cast<VOLUME_DISK_EXTENTS *>(buffer.data());
                const DWORD count = std::min<DWORD>(
                        extents->NumberOfDiskExtents,
                        static_cast<DWORD>((buffer.size() - sizeof(VOLUME_DISK_EXTENTS)) /
                                           sizeof(DISK_EXTENT)));
                CloseHandle(system);
                for (DWORD i = 0; i < count; ++i)
                    if (extents->Extents[i].DiskNumber == candidate.DeviceNumber)
                        return DiskCompare::Same;
                return DiskCompare::Different;
            }

            CloseHandle(system);
            reason = "could not query the system disk";
            return DiskCompare::Error;
        }

        CloseHandle(system);
        return systemNumber.DeviceNumber == candidate.DeviceNumber
                ? DiskCompare::Same : DiskCompare::Different;
    }

    bool validate_opened_device(HANDLE handle, std::string &reason)
    {
        STORAGE_DEVICE_NUMBER candidate {};
        DWORD returned = 0;
        if (!DeviceIoControl(handle, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &candidate,
                             sizeof(candidate), &returned, nullptr) ||
            returned < sizeof(candidate))
        {
            reason = "could not query the device number";
            return false;
        }

        // Any physical disk is usable (internal SATA/eSATA and VM disks are
        // primary use cases); only the disk holding Windows is refused.
        wchar_t windowsDirectory[MAX_PATH] = {};
        if (GetWindowsDirectoryW(windowsDirectory, MAX_PATH) < 2)
        {
            reason = "could not identify the Windows directory";
            return false;
        }

        const DiskCompare windowsCompare =
            compare_system_disk(windowsDirectory, candidate, reason);
        if (windowsCompare == DiskCompare::Error)
            return false;
        if (windowsCompare == DiskCompare::Same)
        {
            reason = "refusing the system disk";
            return false;
        }

        wchar_t systemDirectory[MAX_PATH] = {};
        if (GetSystemDirectoryW(systemDirectory, MAX_PATH) >= 2 &&
            (systemDirectory[0] != windowsDirectory[0] ||
             systemDirectory[1] != windowsDirectory[1]))
        {
            const DiskCompare systemCompare =
                compare_system_disk(systemDirectory, candidate, reason);
            if (systemCompare == DiskCompare::Error)
                return false;
            if (systemCompare == DiskCompare::Same)
            {
                reason = "refusing the boot disk";
                return false;
            }
        }

        return true;
    }
} // namespace

    bool open_device(const std::string &path, bool wantWritable, Device &device,
                     vh::ErrorCode &code, std::string &message)
    {
        const std::wstring widePath = utf8_to_wide(path);
        if (widePath.empty())
        {
            code = vh::ErrorCode::InvalidRequest;
            message = "invalid device path";
            return false;
        }

        HANDLE handle = CreateFileW(widePath.c_str(), GENERIC_READ | GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                    0, nullptr);
        bool writable = wantWritable;

        if (handle == INVALID_HANDLE_VALUE && wantWritable)
        {
            handle = CreateFileW(widePath.c_str(), GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                 0, nullptr);
            writable = false;
        }

        if (handle == INVALID_HANDLE_VALUE)
        {
            const DWORD error = GetLastError();
            code = map_windows_error(error);
            message = "open failed: " + windows_error_text(error);
            return false;
        }

        std::string policyReason;
        if (!validate_opened_device(handle, policyReason))
        {
            CloseHandle(handle);
            code = vh::ErrorCode::InvalidRequest;
            message = policyReason;
            return false;
        }

        GET_LENGTH_INFORMATION lengthInfo {};
        DWORD returned = 0;
        if (!DeviceIoControl(handle, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &lengthInfo,
                             sizeof(lengthInfo), &returned, nullptr))
        {
            const DWORD error = GetLastError();
            CloseHandle(handle);
            code = map_windows_error(error);
            message = "could not determine device length: " + windows_error_text(error);
            return false;
        }

        DISK_GEOMETRY geometry {};
        if (DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0, &geometry,
                            sizeof(geometry), &returned, nullptr) &&
            geometry.BytesPerSector != 0)
        {
            device.sectorSize = geometry.BytesPerSector;
        }
        else
        {
            device.sectorSize = kSectorFallback;
        }

        const bool removable = is_removable_bus(handle);
        std::string contentReason;
        if (!validate_device_content(handle, device.sectorSize, removable, contentReason))
        {
            CloseHandle(handle);
            code = vh::ErrorCode::InvalidRequest;
            message = contentReason;
            return false;
        }

        device.handle = handle;
        device.size = static_cast<uint64_t>(lengthInfo.Length.QuadPart);
        device.writable = writable;
        return true;
    }

    void close_device(Device &device)
    {
        if (device.handle != nullptr)
        {
            CloseHandle(device.handle);
            device.handle = nullptr;
        }
    }

    bool read_device(Device &device, uint64_t position, uint8_t *out, size_t length,
                     size_t &done, vh::ErrorCode &code, std::string &message)
    {
        const uint32_t sector = device.sectorSize != 0 ? device.sectorSize : kSectorFallback;
        const uint64_t start = position - (position % sector);
        const size_t lead = static_cast<size_t>(position - start);
        const size_t window = ((lead + length + sector - 1) / sector) * sector;

        std::vector<uint8_t> buffer;
        if (!read_aligned(device.handle, start, window, buffer))
        {
            code = vh::ErrorCode::IoError;
            message = "read failed: " + windows_error_text(GetLastError());
            return false;
        }

        std::memcpy(out, buffer.data() + lead, length);
        done = length;
        return true;
    }

    bool write_device(Device &device, uint64_t position, const uint8_t *data, size_t length,
                      size_t &done, vh::ErrorCode &code, std::string &message)
    {
        const uint32_t sector = device.sectorSize != 0 ? device.sectorSize : kSectorFallback;

        // Raw disk writes must be sector aligned; do a read-modify-write when the
        // caller asks for a partial sector.
        if ((position % sector) == 0 && (length % sector) == 0)
        {
            LARGE_INTEGER startPosition {};
            startPosition.QuadPart = static_cast<LONGLONG>(position);
            if (!SetFilePointerEx(device.handle, startPosition, nullptr, FILE_BEGIN))
            {
                code = vh::ErrorCode::IoError;
                message = "seek failed: " + windows_error_text(GetLastError());
                return false;
            }

            size_t written = 0;
            while (written < length)
            {
                const DWORD chunk = static_cast<DWORD>(
                        std::min<size_t>(length - written, kMaxIoChunk));
                DWORD count = 0;
                if (!WriteFile(device.handle, data + written, chunk, &count, nullptr) || count == 0)
                {
                    code = vh::ErrorCode::IoError;
                    message = "write failed: " + windows_error_text(GetLastError());
                    return false;
                }
                written += count;
            }

            done = written;
            return true;
        }

        const uint64_t start = position - (position % sector);
        const size_t lead = static_cast<size_t>(position - start);
        const size_t window = ((lead + length + sector - 1) / sector) * sector;

        std::vector<uint8_t> buffer;
        if (!read_aligned(device.handle, start, window, buffer))
        {
            code = vh::ErrorCode::IoError;
            message = "read-modify-write failed: " + windows_error_text(GetLastError());
            return false;
        }

        std::memcpy(buffer.data() + lead, data, length);

        LARGE_INTEGER startPosition {};
        startPosition.QuadPart = static_cast<LONGLONG>(start);
        if (!SetFilePointerEx(device.handle, startPosition, nullptr, FILE_BEGIN))
        {
            code = vh::ErrorCode::IoError;
            message = "seek failed: " + windows_error_text(GetLastError());
            return false;
        }

        size_t written = 0;
        while (written < window)
        {
            const DWORD chunk = static_cast<DWORD>(
                    std::min<size_t>(window - written, kMaxIoChunk));
            DWORD count = 0;
            if (!WriteFile(device.handle, buffer.data() + written, chunk, &count, nullptr) ||
                count == 0)
            {
                code = vh::ErrorCode::IoError;
                message = "write failed: " + windows_error_text(GetLastError());
                return false;
            }
            written += count;
        }

        done = length;
        return true;
    }

namespace
{
    bool enable_security_privilege()
    {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(),
                              TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
            return false;

        LUID luid {};
        if (!LookupPrivilegeValueW(nullptr, L"SeSecurityPrivilege", &luid))
        {
            CloseHandle(token);
            return false;
        }

        TOKEN_PRIVILEGES privileges {};
        privileges.PrivilegeCount = 1;
        privileges.Privileges[0].Luid = luid;
        privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        const bool ok = AdjustTokenPrivileges(token, FALSE, &privileges, 0, nullptr, nullptr) != 0 &&
                        GetLastError() == ERROR_SUCCESS;
        CloseHandle(token);
        return ok;
    }

    // Allow the unprivileged (medium integrity) GUI to talk to a pipe created by
    // this elevated process: grant the owning user full access and label the
    // pipe medium integrity instead of inheriting the creator's high label.
    bool build_pipe_security(PSECURITY_DESCRIPTOR &descriptor, SECURITY_ATTRIBUTES &attributes)
    {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
            return false;

        DWORD size = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &size);
        std::vector<uint8_t> buffer(size);
        const bool tokenOk =
                GetTokenInformation(token, TokenUser, buffer.data(), size, &size) != 0;
        CloseHandle(token);
        if (!tokenOk || size == 0)
            return false;

        auto *user = reinterpret_cast<TOKEN_USER *>(buffer.data());
        LPWSTR sidText = nullptr;
        if (!ConvertSidToStringSidW(user->User.Sid, &sidText))
            return false;

        const std::wstring dacl = std::wstring(L"D:(A;;GA;;;") + sidText + L")";
        LocalFree(sidText);

        // Creating a mandatory label needs SeSecurityPrivilege. Build the whole
        // descriptor (DACL + label) in one SDDL string so it stays self-relative,
        // which is the form CreateNamedPipe expects.
        enable_security_privilege();

        const std::wstring labelled = dacl + L"S:(ML;;NW;;;ME)";
        if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
                    labelled.c_str(), SDDL_REVISION_1, &descriptor, nullptr))
        {
            attributes.nLength = sizeof(attributes);
            attributes.lpSecurityDescriptor = descriptor;
            attributes.bInheritHandle = FALSE;
            return true;
        }

        // Falling back to a DACL-only descriptor keeps the helper usable when the
        // label cannot be set, but the GUI must then run elevated to connect.
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                    dacl.c_str(), SDDL_REVISION_1, &descriptor, nullptr))
            return false;

        attributes.nLength = sizeof(attributes);
        attributes.lpSecurityDescriptor = descriptor;
        attributes.bInheritHandle = FALSE;
        return true;
    }

    bool valid_endpoint_name(const std::string &name)
    {
        if (name.empty() || name.size() > 200)
            return false;
        return std::all_of(name.begin(), name.end(), [](char character) {
            return (character >= 'a' && character <= 'z') ||
                   (character >= 'A' && character <= 'Z') ||
                   (character >= '0' && character <= '9') ||
                   character == '-' || character == '_';
        });
    }

    int run_server(const std::string &endpoint, DWORD clientPid)
    {
        if (!valid_endpoint_name(endpoint))
        {
            std::fprintf(stderr, "invalid endpoint name\n");
            return 2;
        }

        PSECURITY_DESCRIPTOR descriptor = nullptr;
        SECURITY_ATTRIBUTES attributes {};
        if (!build_pipe_security(descriptor, attributes))
        {
            const DWORD error = GetLastError();
            std::fprintf(stderr, "could not build pipe security: %s\n",
                         windows_error_text(error).c_str());
            if (descriptor)
                LocalFree(descriptor);
            return 1;
        }

        const std::wstring pipeName = L"\\\\.\\pipe\\" + utf8_to_wide(endpoint);
        HANDLE pipe = CreateNamedPipeW(
                pipeName.c_str(),
                PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                1, 64 * 1024, 64 * 1024, 0, &attributes);

        if (pipe == INVALID_HANDLE_VALUE)
        {
            const DWORD error = GetLastError();
            std::fprintf(stderr, "CreateNamedPipe failed: %s\n",
                         windows_error_text(error).c_str());
            LocalFree(descriptor);
            return 1;
        }

        // Exit instead of lingering elevated when the GUI never connects. The
        // flag is static because the detached watchdog can outlive run_server.
        static std::atomic<bool> connected {false};
        std::thread([]() {
            for (int second = 0; second < kConnectTimeoutSeconds; ++second)
            {
                if (connected.load())
                    return;
                Sleep(1000);
            }
            if (!connected.load())
                ExitProcess(0);
        }).detach();

        // Rejecting an impostor must not consume the single connection: loop
        // until the expected client connects or the watchdog exits.
        for (;;)
        {
            if (!ConnectNamedPipe(pipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED)
            {
                const DWORD error = GetLastError();
                std::fprintf(stderr, "ConnectNamedPipe failed: %s\n",
                             windows_error_text(error).c_str());
                CloseHandle(pipe);
                LocalFree(descriptor);
                return 1;
            }

            ULONG peerPid = 0;
            if (GetNamedPipeClientProcessId(pipe, &peerPid) && peerPid == clientPid)
                break;

            std::fprintf(stderr, "rejected client pid %lu (expected %lu)\n",
                         static_cast<unsigned long>(peerPid),
                         static_cast<unsigned long>(clientPid));
            FlushFileBuffers(pipe);
            DisconnectNamedPipe(pipe);
        }

        connected.store(true);

        handle_connection(static_cast<vh::StreamHandle>(pipe));
        close_all_devices();

        FlushFileBuffers(pipe);
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
        LocalFree(descriptor);
        return 0;
    }
} // namespace

    int run(int argc, char **argv)
    {
        std::string endpoint;
        DWORD clientPid = 0;
        for (int i = 1; i < argc; ++i)
        {
            const std::string arg = argv[i];
            if (arg == "--endpoint" && i + 1 < argc)
                endpoint = argv[++i];
            else if (arg == "--client-pid" && i + 1 < argc)
            {
                char *end = nullptr;
                errno = 0;
                const unsigned long value = std::strtoul(argv[++i], &end, 10);
                if (errno != 0 || end == nullptr || *end != '\0' || value == 0 ||
                    value > std::numeric_limits<DWORD>::max())
                {
                    std::fprintf(stderr, "invalid --client-pid\n");
                    return 2;
                }
                clientPid = static_cast<DWORD>(value);
            }
        }

        if (endpoint.empty() || clientPid == 0)
        {
            std::fprintf(stderr, "usage: %s --endpoint <pipe-name> --client-pid <pid>\n", argv[0]);
            return 2;
        }

        return run_server(endpoint, clientPid);
    }
} // namespace velocity::helper::server

#endif // _WIN32
