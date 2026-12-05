#ifndef XCONTENTDEVICETITLE_H
#define XCONTENTDEVICETITLE_H

#include <iostream>
#include <vector>
#include <XboxInternals/Stfs/StfsPackage.h>
#include <XboxInternals/Fatx/XContentDeviceItem.h>
#include <XboxInternals/Export.h>

class XBOXINTERNALSSHARED_EXPORT XContentDeviceTitle : public XContentDeviceItem
{
public:
    XContentDeviceTitle();
    XContentDeviceTitle(std::string pathOnDevice, std::string rawName);

    std::wstring GetName() override;
    u8* GetThumbnail() override;
    u32 GetThumbnailSize() override;
    u32 GetTitleID();
    u8* GetProfileID() override;

    std::vector<XContentDeviceItem> titleSaves;

private:
    std::string pathOnDevice;
};

#endif // XCONTENTDEVICETITLE_H
