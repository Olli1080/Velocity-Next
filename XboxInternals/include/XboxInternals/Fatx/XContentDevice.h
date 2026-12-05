#ifndef XCONTENTDEVICE_H
#define XCONTENTDEVICE_H

#include <iostream>
#include <memory>
#include <vector>
#include <iomanip>

#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Fatx/FatxDrive.h>
#include <XboxInternals/IO/FatxIO.h>
#include <XboxInternals/Disc/Svod.h>
#include <XboxInternals/Fatx/XContentDeviceProfile.h>
#include <XboxInternals/Fatx/XContentDeviceSharedItem.h>
#include <XboxInternals/Utils.h>
#include <XboxInternals/Export.h>

class XBOXINTERNALSSHARED_EXPORT XContentDevice
{
public:
    XContentDevice(FatxDrive *drive);
    ~XContentDevice();

    std::unique_ptr<std::vector<XContentDeviceProfile>> profiles;

    std::unique_ptr<std::vector<XContentDeviceSharedItem>> games;
    std::unique_ptr<std::vector<XContentDeviceSharedItem>> dlc;
    std::unique_ptr<std::vector<XContentDeviceSharedItem>> demos;
    std::unique_ptr<std::vector<XContentDeviceSharedItem>> videos;
    std::unique_ptr<std::vector<XContentDeviceSharedItem>> themes;
    std::unique_ptr<std::vector<XContentDeviceSharedItem>> gamerPictures;
    std::unique_ptr<std::vector<XContentDeviceSharedItem>> avatarItems;
    std::unique_ptr<std::vector<XContentDeviceSharedItem>> updates;
    std::unique_ptr<std::vector<XContentDeviceSharedItem>> systemItems;

    bool LoadDevice(void(*progress)(void*, bool) = nullptr, void *arg = nullptr);
    FatxDriveType GetDeviceType();
    u64 GetFreeMemory(void(*progress)(void*, bool) = nullptr, void *arg = nullptr, bool finish = true);
    u64 GetTotalMemory();
    std::wstring GetName();
    void SetName(std::wstring name);
    FatxDrive *GetFatxDrive();

    void CopyFileToLocalDisk(std::string outPath, std::string inPath, void(*progress)(void*, u32, u32) = nullptr, void *arg = nullptr);
    void CopyFileToDevice(std::string outPath, void(*progress)(void*, u32, u32) = nullptr, void *arg = nullptr);
    void CopyFileToRawDevice(std::string outPath, std::string name, std::string inPath, void(*progress)(void*, u32, u32) = nullptr, void *arg = nullptr);
    void DeleteFile(IXContentHeader *package, std::string pathOnDevice);

private:
    FatxDrive *drive;
    Partition *content;

    bool ValidOfflineXuid(std::string xuid);
    bool ValidTitleID(std::string id);
    void GetAllContentItems(FatxFileEntry &titleFolder, std::vector<XContentDeviceItem> &itemsFound, void(*progress)(void*, bool) = nullptr, void *arg = nullptr);
    void CleanupSharedFiles(std::vector<XContentDeviceSharedItem> *category);
};

#endif // XCONTENTDEVICE_H
