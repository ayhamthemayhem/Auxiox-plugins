// The plugin's embedded skin files: juce_add_binary_data (cmake/AuxioxDesktopPlugin.cmake) packs
// <Name>/skins/*, desktop/chrome/<Name>/* and the kit's fonts into namespace AuxioxSkinData, one copy
// per plugin binary. Looked up by original file name.
#include "SkinResources.h"

#include <unordered_map>

#include "AuxioxSkinData.h"

namespace auxiox::desktop {

namespace {

class BinarySkinResources final : public SkinResources
{
public:
    BinarySkinResources()
    {
        for (int i = 0; i < AuxioxSkinData::namedResourceListSize; ++i)
            byName_.emplace(AuxioxSkinData::originalFilenames[i], AuxioxSkinData::namedResourceList[i]);
    }

    bool get(const juce::String& name, const void*& data, size_t& size) const override
    {
        const auto it = byName_.find(name.toStdString());
        if (it == byName_.end()) return false;
        int bytes = 0;
        data = AuxioxSkinData::getNamedResource(it->second.c_str(), bytes);
        size = (size_t)bytes;
        return data != nullptr;
    }

private:
    std::unordered_map<std::string, std::string> byName_;
};

} // namespace

std::unique_ptr<SkinResources> makeEmbeddedSkinResources() { return std::make_unique<BinarySkinResources>(); }

} // namespace auxiox::desktop
