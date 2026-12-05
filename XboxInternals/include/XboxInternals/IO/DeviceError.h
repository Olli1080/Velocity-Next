#pragma once

#include <string>

namespace XboxInternals
{

enum class DeviceErrorCode
{
    None = 0,
    PermissionDenied,
    NotFound,
    Busy,
    IoError,
    InvalidDevice
};

struct DeviceDiagnostic
{
    std::wstring path;
    DeviceErrorCode code = DeviceErrorCode::None;
    std::string message;
};

} // namespace XboxInternals
