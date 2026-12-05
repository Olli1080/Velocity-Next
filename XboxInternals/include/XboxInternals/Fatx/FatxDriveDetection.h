#ifndef FATXDRIVEDETECTION_H
#define FATXDRIVEDETECTION_H

#include <filesystem>
#include <iostream>
#include <vector>
#include <memory>
#include <sstream>
#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/IO/DeviceError.h>
#include <XboxInternals/Export.h>

class XBOXINTERNALSSHARED_EXPORT FatxDriveDetection
{
public:
    static std::vector<std::unique_ptr<FatxDrive>> GetAllFatxDrives(
            std::vector<DeviceDiagnostic> *diagnostics = nullptr);

    // Candidate whole-disk paths, without opening them.
    static std::vector<std::wstring> GetPhysicalDiskPaths();

private:
    // The Xbox360 folders of mounted FAT volumes, where a USB flash drive
    // formatted by the console keeps its Data0000, Data0001, ... files.
    static std::vector<std::filesystem::path> getLogicalDrives();
};

#endif // FATXDRIVEDETECTION_H
