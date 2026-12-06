#pragma once

#include "Common.h"

namespace kene
{

struct ExportOptions
{
    int  bitDepth  = 24;      // 16, 24 or 32 (float)
    bool normalize = false;   // peak normalise to -0.3 dBFS
    bool fullFile  = false;   // whole file with the selection processed in place
};

/** Mixes dry/wet and writes WAV files. Never call from the audio thread. */
class ExportManager
{
public:
    /** wet must have the length of the selection. dryWet is 0..1. */
    static juce::AudioBuffer<float> mix (const juce::AudioBuffer<float>& source, Selection selection,
                                         const juce::AudioBuffer<float>& wet, float dryWet,
                                         const ExportOptions& options);

    /** Returns an empty string on success, otherwise a message. */
    static juce::String writeWav (const juce::File& target, const juce::AudioBuffer<float>& audio,
                                  double sampleRate, int bitDepth);
};

} // namespace kene
