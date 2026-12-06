#pragma once

#include "Common.h"

namespace kene
{

struct AnalysisResult
{
    Selection range;                       // analysed region (file samples)
    float peakDb = -100.0f;
    float rmsDb  = -100.0f;
    std::vector<juce::int64> transients;   // absolute file sample positions
    std::vector<Selection>   silences;     // absolute file sample ranges
    bool   bpmRequested  = false;
    double bpm           = 0.0;            // 0 = not detected
    float  bpmConfidence = 0.0f;           // 0..1

    double silenceSeconds (double sampleRate) const;
};

/** Offline level / transient / silence / tempo analysis. */
class AudioAnalyzer
{
public:
    static AnalysisResult analyze (const juce::AudioBuffer<float>& audio, double sampleRate,
                                   Selection range, bool detectBpm);
};

} // namespace kene
