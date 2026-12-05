// POSIX side of the device helper (Linux and macOS): block device
// descriptors and the Unix socket. The whole file is skipped on Windows;
// helper_windows.cpp is its counterpart.
#if !defined(_WIN32)

#include "helper_platform.h"
#include "device_validation.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>

#include <fcntl.h>
#include <limits.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#if defined(__linux__)
#include <linux/fs.h>
#include <sys/ioctl.h>
#elif defined(__APPLE__)
#include <sys/disk.h>
#include <sys/ioctl.h>
#endif

namespace velocity::helper::server
{
namespace
{
    bool read_device_length(int fd, uint64_t &size)
    {
#if defined(__linux__)
        uint64_t bytes = 0;
        if (ioctl(fd, BLKGETSIZE64, &bytes) == 0)
        {
            size = bytes;
            return true;
        }
#elif defined(__APPLE__)
        uint64_t blocks = 0;
        uint32_t blockSize = 0;
        if (ioctl(fd, DKIOCGETBLOCKCOUNT, &blocks) == 0 &&
            ioctl(fd, DKIOCGETBLOCKSIZE, &blockSize) == 0)
        {
            size = blocks * blockSize;
            return true;
        }
#endif
        const off_t end = lseek(fd, 0, SEEK_END);
        if (end < 0)
            return false;
        size = static_cast<uint64_t>(end);
        return true;
    }
} // namespace

    bool open_device(const std::string &path, bool wantWritable, Device &device,
                     vh::ErrorCode &code, std::string &message)
    {
        bool writable = wantWritable;
        // O_EXCL makes the kernel reject a disk (or any partition) that is
        // mounted, swap or held by dm/md. O_NONBLOCK/O_NOCTTY stop a swapped
        // FIFO or tty from blocking before the descriptor is revalidated.
        const int baseFlags = O_CLOEXEC | O_EXCL | O_NONBLOCK | O_NOCTTY;
        int fd = open(path.c_str(), (writable ? O_RDWR : O_RDONLY) | baseFlags);
        if (fd < 0 && writable && (errno == EACCES || errno == EROFS))
        {
            fd = open(path.c_str(), O_RDONLY | baseFlags);
            writable = false;
        }
        if (fd < 0)
        {
            const int error = errno;
            if (error == EBUSY)
                message = "device is mounted or in use";
            else
                message = std::string("open failed: ") + std::strerror(error);

            code = (error == EACCES || error == EROFS || error == EBUSY)
                    ? vh::ErrorCode::AccessDenied
                    : vh::ErrorCode::IoError;
            return false;
        }

        // Re-validate the opened descriptor, not just the path: a symlink or
        // mount can change between ValidateDevicePath and open(). This also
        // rejects the root/boot/swap disk if the path resolved to it.
        std::string policyReason;
        if (!vh::ValidateOpenedDevice(fd, policyReason))
        {
            close(fd);
            code = vh::ErrorCode::InvalidRequest;
            message = policyReason.empty() ? "device failed the allowlist" : policyReason;
            return false;
        }

        std::string contentReason;
        if (!vh::ValidateDeviceContent(fd, contentReason))
        {
            close(fd);
            code = vh::ErrorCode::InvalidRequest;
            message = contentReason.empty() ? "not an Xbox drive" : contentReason;
            return false;
        }

        // The descriptor is now known to be a plain block device; blocking I/O
        // is fine and expected for the actual reads/writes.
        const int statusFlags = fcntl(fd, F_GETFL);
        if (statusFlags >= 0)
            fcntl(fd, F_SETFL, statusFlags & ~O_NONBLOCK);

        uint64_t size = 0;
        if (!read_device_length(fd, size))
        {
            close(fd);
            code = vh::ErrorCode::IoError;
            message = "could not determine device length";
            return false;
        }

        device.fd = fd;
        device.size = size;
        device.writable = writable;
        return true;
    }

    void close_device(Device &device)
    {
        if (device.fd >= 0)
        {
            close(device.fd);
            device.fd = -1;
        }
    }

    bool read_device(Device &device, uint64_t position, uint8_t *out, size_t length,
                     size_t &done, vh::ErrorCode &code, std::string &message)
    {
        size_t offset = 0;
        while (offset < length)
        {
            const ssize_t count = pread(device.fd, out + offset, length - offset,
                                        static_cast<off_t>(position + offset));
            if (count < 0)
            {
                if (errno == EINTR)
                    continue;
                code = vh::ErrorCode::IoError;
                message = std::string("read failed: ") + std::strerror(errno);
                return false;
            }
            if (count == 0)
                break;
            offset += static_cast<size_t>(count);
        }

        done = offset;
        return true;
    }

    bool write_device(Device &device, uint64_t position, const uint8_t *data, size_t length,
                      size_t &done, vh::ErrorCode &code, std::string &message)
    {
        size_t offset = 0;
        while (offset < length)
        {
            const ssize_t count = pwrite(device.fd, data + offset, length - offset,
                                         static_cast<off_t>(position + offset));
            if (count < 0)
            {
                if (errno == EINTR)
                    continue;
                code = vh::ErrorCode::IoError;
                message = std::string("write failed: ") + std::strerror(errno);
                return false;
            }
            if (count == 0)
            {
                code = vh::ErrorCode::IoError;
                message = "write failed: short write";
                return false;
            }
            offset += static_cast<size_t>(count);
        }

        done = offset;
        return true;
    }

namespace
{
    bool peer_is_velocity(pid_t pid)
    {
#if defined(__linux__)
        char link[64] = {};
        std::snprintf(link, sizeof(link), "/proc/%d/exe", static_cast<int>(pid));
        char target[PATH_MAX] = {};
        const ssize_t length = readlink(link, target, sizeof(target) - 1);
        if (length <= 0)
            return false;
        target[length] = 0;

        struct stat peerStatus {};
        if (stat(target, &peerStatus) != 0)
            return false;

        // Compare inodes with the real VelocityNext next to this helper. A
        // basename check accepts any file called VelocityNext and rejects
        // wrapper/renamed launches.
        char self[PATH_MAX] = {};
        const ssize_t selfLength = readlink("/proc/self/exe", self, sizeof(self) - 1);
        if (selfLength <= 0)
            return false;
        self[selfLength] = 0;

        const std::filesystem::path directory = std::filesystem::path(self).parent_path();
        for (const char *name : {"VelocityNext", "VelocityNext.exe"})
        {
            struct stat candidate {};
            if (stat((directory / name).c_str(), &candidate) == 0 &&
                candidate.st_dev == peerStatus.st_dev && candidate.st_ino == peerStatus.st_ino)
                return true;
        }
        return false;
#else
        // macOS has no /proc; the uid and LOCAL_PEERPID checks still apply.
        (void)pid;
        return true;
#endif
    }

    bool parse_unsigned(const char *text, unsigned long &out)
    {
        if (text == nullptr || *text == '\0')
            return false;

        char *end = nullptr;
        errno = 0;
        const unsigned long value = std::strtoul(text, &end, 10);
        if (errno != 0 || end == nullptr || *end != '\0')
            return false;

        out = value;
        return true;
    }

    bool parse_pid(const char *text, pid_t &out)
    {
        unsigned long value = 0;
        if (!parse_unsigned(text, value) || value == 0 ||
            value > static_cast<unsigned long>(std::numeric_limits<pid_t>::max()))
            return false;

        out = static_cast<pid_t>(value);
        return true;
    }

    uid_t invoking_uid()
    {
        unsigned long value = 0;
        if (parse_unsigned(std::getenv("PKEXEC_UID"), value))
            return static_cast<uid_t>(value);
        if (parse_unsigned(std::getenv("SUDO_UID"), value))
            return static_cast<uid_t>(value);
        return getuid();
    }

    bool valid_endpoint_path(const std::string &endpoint, uid_t allowedUid, std::string &reason)
    {
        if (endpoint.empty() || endpoint.size() >= 100 ||
            endpoint.find('\0') != std::string::npos || endpoint.front() != '/')
        {
            reason = "invalid endpoint path";
            return false;
        }

        const std::filesystem::path path(endpoint);
        const std::string base = path.filename().string();
        const std::string uid = std::to_string(static_cast<unsigned long>(allowedUid));
        const std::string prefix = "vdh-" + uid + "-";
        if (base.rfind(prefix, 0) != 0 || base.size() < prefix.size() + 8 + 5 ||
            base.compare(base.size() - 5, 5, ".sock") != 0)
        {
            reason = "unexpected endpoint name";
            return false;
        }

        const std::string token = base.substr(prefix.size(), base.size() - prefix.size() - 5);
        if (token.size() < 8 || token.size() > 40 ||
            !std::all_of(token.begin(), token.end(), [](unsigned char character) {
                return std::isalnum(character) != 0 || character == '-';
            }))
        {
            reason = "unexpected endpoint name";
            return false;
        }

        struct stat dirStatus {};
        const std::string directory = path.parent_path().string();
        if (directory.empty() || lstat(directory.c_str(), &dirStatus) != 0 ||
            !S_ISDIR(dirStatus.st_mode))
        {
            reason = "endpoint directory is not usable";
            return false;
        }

        // A private per-user runtime directory, or the sticky system temp dir.
        const bool privateDir = dirStatus.st_uid == allowedUid &&
                                (dirStatus.st_mode & (S_IWGRP | S_IWOTH)) == 0;
        const bool stickyTemp = (dirStatus.st_mode & S_ISVTX) != 0 &&
                                (dirStatus.st_mode & S_IWOTH) != 0;
        if (!privateDir && !stickyTemp)
        {
            reason = "endpoint directory is not private";
            return false;
        }

        return true;
    }

    int run_server(const std::string &endpoint, uid_t allowedUid, pid_t clientPid)
    {
        signal(SIGPIPE, SIG_IGN);

        const int server = socket(AF_UNIX, SOCK_STREAM, 0);
        if (server < 0)
        {
            std::fprintf(stderr, "socket: %s\n", std::strerror(errno));
            return 1;
        }

        std::string endpointReason;
        if (!valid_endpoint_path(endpoint, allowedUid, endpointReason))
        {
            std::fprintf(stderr, "invalid endpoint: %s\n", endpointReason.c_str());
            close(server);
            return 2;
        }

        sockaddr_un addr {};
        addr.sun_family = AF_UNIX;
        if (endpoint.size() >= sizeof(addr.sun_path))
        {
            std::fprintf(stderr, "endpoint path too long\n");
            close(server);
            return 1;
        }
        std::strncpy(addr.sun_path, endpoint.c_str(), sizeof(addr.sun_path) - 1);
        unlink(endpoint.c_str());

        // Create the socket as the invoking user. Doing chown/chmod by path
        // after a root bind() would follow a symlink planted in the user-owned
        // runtime directory and hand over e.g. /etc/shadow.
        const bool elevated = geteuid() == 0;
        if (elevated && seteuid(allowedUid) != 0)
        {
            std::fprintf(stderr, "seteuid: %s\n", std::strerror(errno));
            close(server);
            return 1;
        }

        const mode_t previousUmask = umask(0177);
        const int bindResult = bind(server, reinterpret_cast<sockaddr *>(&addr), sizeof(addr));
        umask(previousUmask);

        if (elevated && seteuid(0) != 0)
        {
            std::fprintf(stderr, "could not restore root privileges\n");
            if (bindResult == 0)
                unlink(endpoint.c_str());
            close(server);
            return 1;
        }

        if (bindResult != 0 || listen(server, 1) != 0)
        {
            std::fprintf(stderr, "bind/listen: %s\n", std::strerror(errno));
            close(server);
            unlink(endpoint.c_str());
            return 1;
        }

        // Do not linger privileged if the GUI never connects. Rejecting a
        // rogue connection must not kill the helper: loop until the real peer
        // connects or the alarm fires.
        alarm(static_cast<unsigned int>(kConnectTimeoutSeconds));

        int client = -1;
        for (;;)
        {
            client = accept(server, nullptr, nullptr);
            if (client < 0)
                break;

            bool peerAllowed = false;
#if defined(__linux__)
            ucred credentials {};
            socklen_t credentialsLength = sizeof(credentials);
            peerAllowed = getsockopt(client, SOL_SOCKET, SO_PEERCRED, &credentials,
                                     &credentialsLength) == 0 &&
                          credentials.uid == allowedUid &&
                          credentials.pid == clientPid &&
                          peer_is_velocity(credentials.pid);
#elif defined(__APPLE__)
            uid_t peerUid = 0;
            gid_t peerGid = 0;
            peerAllowed = getpeereid(client, &peerUid, &peerGid) == 0 && peerUid == allowedUid;
#if defined(LOCAL_PEERPID)
            if (peerAllowed)
            {
                pid_t peerPid = 0;
                socklen_t peerPidLength = sizeof(peerPid);
                if (getsockopt(client, SOL_LOCAL, LOCAL_PEERPID, &peerPid, &peerPidLength) != 0 ||
                    peerPid != clientPid)
                    peerAllowed = false;
            }
#else
            peerAllowed = false;
#endif
#else
            peerAllowed = false;
#endif

            if (peerAllowed)
                break;

            std::fprintf(stderr, "rejected client uid/pid\n");
            close(client);
            client = -1;
        }
        alarm(0);

        if (client < 0)
        {
            std::fprintf(stderr, "accept: %s\n", std::strerror(errno));
            close(server);
            unlink(endpoint.c_str());
            return 1;
        }

        handle_connection(client);
        close_all_devices();

        close(client);
        close(server);
        unlink(endpoint.c_str());
        return 0;
    }
} // namespace

    int run(int argc, char **argv)
    {
        std::string endpoint;

        uid_t allowedUid = getuid();
        pid_t clientPid = 0;

        for (int i = 1; i < argc; ++i)
        {
            const std::string arg = argv[i];
            if (arg == "--endpoint" && i + 1 < argc)
                endpoint = argv[++i];
            else if (arg == "--uid" && i + 1 < argc)
            {
                unsigned long value = 0;
                if (!parse_unsigned(argv[++i], value) ||
                    value > std::numeric_limits<uid_t>::max())
                {
                    std::fprintf(stderr, "invalid --uid\n");
                    return 2;
                }
                allowedUid = static_cast<uid_t>(value);
            }
            else if (arg == "--client-pid" && i + 1 < argc)
            {
                if (!parse_pid(argv[++i], clientPid))
                {
                    std::fprintf(stderr, "invalid --client-pid\n");
                    return 2;
                }
            }
        }

        if (endpoint.empty() || clientPid <= 0)
        {
            std::fprintf(stderr, "usage: %s --endpoint <socket> [--uid <uid>] --client-pid <pid>\n",
                         argv[0]);
            return 2;
        }

        const uid_t expectedUid = invoking_uid();
        if (allowedUid != expectedUid)
        {
    #if defined(__APPLE__)
            // osascript does not export the invoking uid. The endpoint directory
            // must still be owned by allowedUid (valid_endpoint_path), and the peer
            // uid check still requires that user.
            if (getuid() != 0 || geteuid() != 0)
    #endif
            {
                std::fprintf(stderr, "--uid does not match the invoking user\n");
                return 2;
            }
        }

        return run_server(endpoint, allowedUid, clientPid);
    }
} // namespace velocity::helper::server

#endif // !_WIN32
