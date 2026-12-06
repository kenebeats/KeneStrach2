#pragma once

#include "Common.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace kene
{

/** Decodes WAV / MP3 / AIFF files. Never call from the audio thread. */
class AudioFileManager
{
public:
    struct Result
    {
        std::shared_ptr<const AudioClip> clip;
        juce::String error;
    };

    static juce::String wildcard() { return "*.wav;*.mp3;*.aif;*.aiff"; }
    static bool isSupported (const juce::File& file);
    static Result load (const juce::File& file);
};

} // namespace kene
