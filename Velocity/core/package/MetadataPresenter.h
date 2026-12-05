#ifndef VELOCITY_CORE_PACKAGE_METADATAPRESENTER_H
#define VELOCITY_CORE_PACKAGE_METADATAPRESENTER_H

// The metadata dialog: shows a package header's fields and writes them back.
// The certificate, volume descriptor, license and transfer flag dialogs edit
// the header directly; save() writes their changes too.

#include "package/MetadataForm.h"

class IUserPrompt;

namespace PackageEditing
{

class IMetadataView
{
public:
    virtual ~IMetadataView() = default;
    virtual void showMetadata(const MetadataForm &form) = 0;
};

class MetadataPresenter
{
public:
    MetadataPresenter(IMetadataView &view, IUserPrompt &prompt, XContentHeader &header, bool pec);

    void load();
    // Checks the fields and writes the header; false (and the problem shown)
    // if it wasn't saved, so the dialog stays open.
    bool save(const MetadataForm &form);

private:
    IMetadataView &view;
    IUserPrompt &prompt;
    XContentHeader &header;
    bool pec;
};

} // namespace PackageEditing

#endif // VELOCITY_CORE_PACKAGE_METADATAPRESENTER_H
