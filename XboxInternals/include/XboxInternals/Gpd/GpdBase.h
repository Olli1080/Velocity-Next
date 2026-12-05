#pragma once

#include <iostream>
#include <XboxInternals/Gpd/Xdbf.h>
#include <XboxInternals/Gpd/XdbfDefinitions.h>
#include <memory>
#include <vector>

#include <XboxInternals/Export.h>

namespace XboxInternals
{

class XBOXINTERNALS_EXPORT GpdBase
{
public:
    explicit GpdBase(std::shared_ptr<FileIO> io);
    explicit GpdBase(FileIO *io) : GpdBase(std::shared_ptr<FileIO>(io)) {}
    explicit GpdBase(std::string gpdPath);

    virtual ~GpdBase() = default;
    std::unique_ptr<Xdbf> xdbf;

    std::vector<ImageEntry> images;
    std::vector<StringEntry> strings;
    std::vector<SettingEntry> settings;

    // Description: delete the setting entry passed in from the xdbf file
    void DeleteSettingEntry(SettingEntry setting);

    // Description: delete an image entry
    void DeleteImageEntry(ImageEntry image);

    // Description: create a new setting entry, leave the entry field of the setting entry struct blank, this function will set that info
    void CreateSettingEntry(SettingEntry *setting, u64 entryID);

    // Description: create a new image entry
    void CreateImageEntry(ImageEntry *image, u64 entryID);

    // Description: Write the setting entry to the file
    void WriteSettingEntry(SettingEntry &setting);

    // Description: Write the image entry to the file
    void WriteImageEntry(ImageEntry image);

    // Description: close all open resources attatched to the file
    void Close();

    // Description: remove all of the unused memory
    void Clean();

    // Description: get a setting entry from its id
    SettingEntry GetSetting(u64 id);

protected:
    std::shared_ptr<FileIO> io;

private:
    // Description: read the string entry passed in
    std::wstring readStringEntry(XdbfEntry entry);

    // Description: read the setting entry passed in
    SettingEntry readSettingEntry(XdbfEntry entry);

    // read in all of the images, settings, and strings
    void init();
};

} // namespace XboxInternals
