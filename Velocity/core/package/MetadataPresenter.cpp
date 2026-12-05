#include "package/MetadataPresenter.h"

#include <XboxInternals/Error.h>

#include "UserPrompt.h"

#include <exception>

using namespace XboxInternals;

namespace PackageEditing
{

MetadataPresenter::MetadataPresenter(IMetadataView &view, IUserPrompt &prompt, XContentHeader &header, bool pec) :
    view(view), prompt(prompt), header(header), pec(pec)
{
}

void MetadataPresenter::load()
{
    view.showMetadata(ReadMetadata(header, pec));
    prompt.showStatus("Loaded metadata successfully");
}

bool MetadataPresenter::save(const MetadataForm &form)
{
    if (const std::optional<MetadataProblem> problem = ApplyMetadata(form, header))
    {
        prompt.showWarning(problem->title, problem->message);
        return false;
    }

    QString error;
    try
    {
        header.WriteMetaData();
        header.FixHeaderHash();
    }
    catch (const XboxInternals::Error &message)
    {
        error = QString::fromUtf8(message.what());
    }
    catch (const std::exception &e)
    {
        error = QString::fromUtf8(e.what());
    }

    if (!error.isEmpty())
    {
        prompt.showError("Error", "Failed to save metadata.\n\n" + error);
        return false;
    }

    prompt.showStatus("Saved metadata successfully");
    return true;
}

} // namespace PackageEditing
