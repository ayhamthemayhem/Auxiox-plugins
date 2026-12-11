// SkinResources: where the desktop editor finds the skin's files by name ("TUI.json", "bg_main.png",
// "keybar.png", "TitilliumWeb-SemiBold.ttf"): the plugin's embedded copy (BinarySkinResources, built
// from <Name>/skins/, desktop/chrome/<Name>/ and the kit's fonts), or folders on disk (the snapshot tool).
#pragma once

#include <map>

#include <juce_gui_basics/juce_gui_basics.h>

namespace auxiox::desktop {

class SkinResources
{
public:
    virtual ~SkinResources() = default;

    // The file's bytes; false if there is no such file. The memory stays valid for the object's life.
    virtual bool get(const juce::String& name, const void*& data, size_t& size) const = 0;

    bool has(const juce::String& name) const;
    juce::String text(const juce::String& name) const;
    juce::Image image(const juce::String& name) const;   // decoded on first use, then kept (see release())
    juce::Typeface::Ptr typeface(const juce::String& name) const;

    // Keeps only the decoded images named in `keep` (the page on screen); the rest decode again when needed.
    void release(const juce::StringArray& keep) const;

private:
    mutable std::map<juce::String, juce::Image> images_;
    mutable std::map<juce::String, juce::Typeface::Ptr> typefaces_;
};

// Files from folders on disk, looked up in order (the first folder that has the name wins).
class FolderSkinResources final : public SkinResources
{
public:
    explicit FolderSkinResources(juce::Array<juce::File> folders) : folders_(std::move(folders)) {}
    bool get(const juce::String& name, const void*& data, size_t& size) const override;

private:
    juce::Array<juce::File> folders_;
    mutable std::map<juce::String, juce::MemoryBlock> files_;
};

// The plugin's embedded files (defined in BinarySkinResources.cpp, compiled into each plugin).
std::unique_ptr<SkinResources> makeEmbeddedSkinResources();

} // namespace auxiox::desktop
