// Privileged device helper: speaks the protocol from protocol.h and keeps
// the open device handles. Opening, reading and writing devices and serving
// the connection live in helper_windows.cpp and helper_posix.cpp.
#include "protocol.h"
#include "device_validation.h"
#include "helper_platform.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace velocity::helper::server
{
namespace
{
    std::map<uint32_t, Device> g_devices;
    uint32_t g_nextHandle = 1;

    void send_frame(vh::StreamHandle stream, vh::MessageType type, uint32_t requestId,
                    const std::vector<uint8_t> &payload)
    {
        vh::Header header;
        header.magic = vh::kMagic;
        header.version = vh::kVersion;
        header.type = type;
        header.requestId = requestId;
        header.payloadLength = static_cast<uint32_t>(payload.size());

        const auto encoded = vh::encode_header(header);
        vh::write_full(stream, encoded.data(), encoded.size());
        if (!payload.empty())
            vh::write_full(stream, payload.data(), payload.size());
    }

    void send_error(vh::StreamHandle stream, uint32_t requestId, vh::ErrorCode code,
                    const std::string &message)
    {
        send_frame(stream, vh::MessageType::Error, requestId, vh::encode_error(code, message));
    }

    void handle_open(vh::StreamHandle stream, uint32_t requestId,
                     const std::vector<uint8_t> &payload)
    {
        if (payload.size() < 5)
        {
            send_error(stream, requestId, vh::ErrorCode::InvalidRequest, "invalid open request");
            return;
        }

        const uint8_t mode = payload[0];
        size_t offset = 1;
        uint32_t pathLength = 0;

        if (!vh::read_u32(payload.data(), payload.size(), offset, pathLength) ||
            offset + pathLength > payload.size() ||
            pathLength == 0 ||
            pathLength > 4096)
        {
            send_error(stream, requestId, vh::ErrorCode::InvalidRequest, "invalid device path");
            return;
        }

        const std::string path(reinterpret_cast<const char *>(payload.data() + offset), pathLength);
        std::string pathReason;
        if (!vh::ValidateDevicePath(path, pathReason))
        {
            send_error(stream, requestId, vh::ErrorCode::InvalidRequest,
                       pathReason.empty() ? "path is not an allowed device" : pathReason);
            return;
        }

        if (g_devices.size() >= vh::kMaxHandles)
        {
            send_error(stream, requestId, vh::ErrorCode::OutOfHandles, "too many open handles");
            return;
        }

        const bool writable = mode == static_cast<uint8_t>(vh::OpenMode::ReadWrite);

        Device device;
        vh::ErrorCode code = vh::ErrorCode::None;
        std::string message;
        if (!open_device(path, writable, device, code, message))
        {
            send_error(stream, requestId, code, message);
            return;
        }

        const uint32_t handle = g_nextHandle++;
        g_devices[handle] = device;

        std::vector<uint8_t> response;
        vh::append_u32(response, handle);
        vh::append_u64(response, device.size);
        response.push_back(device.writable ? 1 : 0);
        send_frame(stream, vh::MessageType::Open, requestId, response);
    }

    void handle_read(vh::StreamHandle stream, uint32_t requestId,
                     const std::vector<uint8_t> &payload)
    {
        size_t offset = 0;
        uint32_t handle = 0;
        uint64_t position = 0;
        uint32_t length = 0;

        if (!vh::read_u32(payload.data(), payload.size(), offset, handle) ||
            !vh::read_u64(payload.data(), payload.size(), offset, position) ||
            !vh::read_u32(payload.data(), payload.size(), offset, length) ||
            length > vh::kMaxPayload)
        {
            send_error(stream, requestId, vh::ErrorCode::InvalidRequest, "invalid read request");
            return;
        }

        auto it = g_devices.find(handle);
        if (it == g_devices.end())
        {
            send_error(stream, requestId, vh::ErrorCode::NotFound, "unknown handle");
            return;
        }

        Device &device = it->second;
        if (position > device.size || length > device.size - position)
        {
            send_error(stream, requestId, vh::ErrorCode::RangeError, "read outside device");
            return;
        }

        std::vector<uint8_t> data(length);
        size_t done = 0;
        vh::ErrorCode code = vh::ErrorCode::None;
        std::string message;
        if (!read_device(device, position, data.data(), length, done, code, message))
        {
            send_error(stream, requestId, code, message);
            return;
        }

        data.resize(done);
        send_frame(stream, vh::MessageType::Read, requestId, data);
    }

    void handle_write(vh::StreamHandle stream, uint32_t requestId,
                      const std::vector<uint8_t> &payload)
    {
        size_t offset = 0;
        uint32_t handle = 0;
        uint64_t position = 0;
        uint32_t length = 0;

        if (!vh::read_u32(payload.data(), payload.size(), offset, handle) ||
            !vh::read_u64(payload.data(), payload.size(), offset, position) ||
            !vh::read_u32(payload.data(), payload.size(), offset, length) ||
            offset + length > payload.size() ||
            length > vh::kMaxPayload)
        {
            send_error(stream, requestId, vh::ErrorCode::InvalidRequest, "invalid write request");
            return;
        }

        auto it = g_devices.find(handle);
        if (it == g_devices.end())
        {
            send_error(stream, requestId, vh::ErrorCode::NotFound, "unknown handle");
            return;
        }

        Device &device = it->second;
        if (!device.writable)
        {
            send_error(stream, requestId, vh::ErrorCode::AccessDenied, "handle is read-only");
            return;
        }
        if (position > device.size || length > device.size - position)
        {
            send_error(stream, requestId, vh::ErrorCode::RangeError, "write outside device");
            return;
        }

        size_t done = 0;
        vh::ErrorCode code = vh::ErrorCode::None;
        std::string message;
        if (!write_device(device, position, payload.data() + offset, length, done, code, message))
        {
            send_error(stream, requestId, code, message);
            return;
        }

        std::vector<uint8_t> response;
        vh::append_u32(response, static_cast<uint32_t>(done));
        send_frame(stream, vh::MessageType::Write, requestId, response);
    }

} // namespace

    void handle_connection(vh::StreamHandle stream)
    {
        while (true)
        {
            uint8_t headerBytes[vh::kHeaderSize];
            if (!vh::read_full(stream, headerBytes, sizeof(headerBytes)))
                return;

            vh::Header header;
            if (!vh::decode_header(headerBytes, sizeof(headerBytes), header))
                return;

            std::vector<uint8_t> payload(header.payloadLength);
            if (!payload.empty() && !vh::read_full(stream, payload.data(), payload.size()))
                return;

            switch (header.type)
            {
            case vh::MessageType::Hello:
            {
                std::vector<uint8_t> response;
                vh::append_u32(response, vh::kVersion);
                vh::append_u32(response, 3); // read, write, range validation
                send_frame(stream, vh::MessageType::Hello, header.requestId, response);
                break;
            }
            case vh::MessageType::Open:
                handle_open(stream, header.requestId, payload);
                break;
            case vh::MessageType::Read:
                handle_read(stream, header.requestId, payload);
                break;
            case vh::MessageType::Write:
                handle_write(stream, header.requestId, payload);
                break;
            case vh::MessageType::Length:
            {
                size_t offset = 0;
                uint32_t handle = 0;
                if (!vh::read_u32(payload.data(), payload.size(), offset, handle))
                {
                    send_error(stream, header.requestId, vh::ErrorCode::InvalidRequest, "invalid length request");
                    break;
                }
                auto it = g_devices.find(handle);
                if (it == g_devices.end())
                {
                    send_error(stream, header.requestId, vh::ErrorCode::NotFound, "unknown handle");
                    break;
                }
                std::vector<uint8_t> response;
                vh::append_u64(response, it->second.size);
                send_frame(stream, vh::MessageType::Length, header.requestId, response);
                break;
            }
            case vh::MessageType::Close:
            {
                size_t offset = 0;
                uint32_t handle = 0;
                if (!vh::read_u32(payload.data(), payload.size(), offset, handle))
                {
                    send_error(stream, header.requestId, vh::ErrorCode::InvalidRequest, "invalid close request");
                    break;
                }
                auto it = g_devices.find(handle);
                if (it == g_devices.end())
                {
                    send_error(stream, header.requestId, vh::ErrorCode::NotFound, "unknown handle");
                    break;
                }
                close_device(it->second);
                g_devices.erase(it);
                send_frame(stream, vh::MessageType::Close, header.requestId, {});
                break;
            }
            case vh::MessageType::Ping:
                send_frame(stream, vh::MessageType::Ping, header.requestId, {});
                break;
            default:
                send_error(stream, header.requestId, vh::ErrorCode::Unsupported, "unsupported message");
                break;
            }
        }
    }

    void close_all_devices()
    {
        for (auto &entry : g_devices)
            close_device(entry.second);
        g_devices.clear();
    }
} // namespace velocity::helper::server

int main(int argc, char **argv)
{
    return velocity::helper::server::run(argc, argv);
}
