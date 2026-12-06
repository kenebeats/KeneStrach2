#pragma once

#include "AudioAnalyzer.h"
#include "Common.h"

namespace kene
{

/** Deterministic offline scratch renderer.

    The output has exactly the length of the selection and stays time-aligned with
    it, so the original and the scratched signal can be mixed or A/B compared
    sample for sample. The same source, settings and seed always give the same
    result. */
class ScratchEngine
{
public:
    static juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& source, double sampleRate,
                                            Selection selection, const ScratchSettings& settings,
                                            const AnalysisResult* analysis, juce::uint64 seed);
};

} // namespace kene
