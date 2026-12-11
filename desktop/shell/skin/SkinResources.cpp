#include "SkinResources.h"

namespace auxiox::desktop {

bool SkinResources::has(const juce::String& name) const
{
    const void* data = nullptr;
    size_t size = 0;
    return get(name, data, size);
}

juce::String SkinResources::text(const juce::String& name) const
{
    const void* data = nullptr;
    size_t size = 0;
    if (!get(name, data, size)) return {};
    return juce::String::fromUTF8(static_cast<const char*>(data), (int)size);
}

juce::Image SkinResources::image(const juce::String& name) const
{
    if (auto it = images_.find(name); it != images_.end()) return it->second;
    const void* data = nullptr;
    size_t size = 0;
    juce::Image img;
    if (get(name, data, size)) img = juce::ImageFileFormat::loadFrom(data, size);
    images_[name] = img;
    return img;
}

juce::Typeface::Ptr SkinResources::typeface(const juce::String& name) const
{
    if (auto it = typefaces_.find(name); it != typefaces_.end()) return it->second;
    const void* data = nullptr;
    size_t size = 0;
    juce::Typeface::Ptr face;
    if (get(name, data, size)) face = juce::Typeface::createSystemTypefaceFor(data, size);
    typefaces_[name] = face;
    return face;
}

void SkinResources::release(const juce::StringArray& keep) const
{
    for (auto it = images_.begin(); it != images_.end();)
        it = keep.contains(it->first) ? std::next(it) : images_.erase(it);
}

bool FolderSkinResources::get(const juce::String& name, const void*& data, size_t& size) const
{
    auto it = files_.find(name);
    if (it == files_.end())
    {
        juce::MemoryBlock block;
        for (const auto& folder : folders_)
            if (folder.getChildFile(name).loadFileAsData(block)) break;
        if (block.isEmpty()) return false;
        it = files_.emplace(name, std::move(block)).first;
    }
    data = it->second.getData();
    size = it->second.getSize();
    return true;
}

} // namespace auxiox::desktop
