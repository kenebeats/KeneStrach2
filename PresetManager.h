#pragma once

#include "Common.h"

namespace kene
{

struct Preset
{
    juce::String name;
    ScratchSettings settings;     // bpm is not part of a preset
    float dryWet = 1.0f;          // 0..1
    bool  factory = false;
};

/** Factory presets plus user presets stored as small XML files. */
class PresetManager
{
public:
    explicit PresetManager (juce::File userDirectory = defaultDirectory());

    static juce::File defaultDirectory();

    const std::vector<Preset>& presets() const { return list; }
    void refresh();
    int indexOf (const juce::String& name) const;

    /** Returns an empty string on success. Factory names cannot be overwritten. */
    juce::String save (const juce::String& name, const ScratchSettings& settings, float dryWet);
    bool remove (const juce::String& name);

private:
    juce::File fileFor (const juce::String& name) const;

    juce::File directory;
    std::vector<Preset> list;
};

} // namespace kene
