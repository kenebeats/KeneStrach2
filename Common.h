#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <memory>
#include <vector>

namespace kene
{

constexpr int    kMaxChannels = 16;
constexpr double kMaxSeconds  = 600.0;

enum class ScratchMode { dj = 0, vocal, baby, backspin, transformer, crab, reverse, random, count };

inline juce::StringArray scratchModeNames()
{
    return { "DJ Scratch", "Vocal Scratch", "Baby Scratch", "Backspin",
             "Transformer", "Crab Scratch", "Reverse Scratch", "Random Scratch" };
}

struct ScratchSettings
{
    float       amount    = 0.6f;   // 0..1  fraction of the timeline that is scratched
    float       speed     = 1.0f;   // 0.25..4
    float       variation = 0.5f;   // 0..1
    ScratchMode mode      = ScratchMode::dj;
    double      bpm       = 0.0;    // 0 = free timing

    bool operator== (const ScratchSettings& o) const
    {
        return amount == o.amount && speed == o.speed && variation == o.variation
               && mode == o.mode && bpm == o.bpm;
    }
    bool operator!= (const ScratchSettings& o) const { return ! (*this == o); }
};

/** Half-open sample range [start, end). */
struct Selection
{
    juce::int64 start = 0;
    juce::int64 end   = 0;

    juce::int64 length() const { return end - start; }
    bool operator== (const Selection& o) const { return start == o.start && end == o.end; }
    bool operator!= (const Selection& o) const { return ! (*this == o); }

    Selection clampedTo (juce::int64 total) const
    {
        Selection s;
        s.start = juce::jlimit<juce::int64> (0, total, start);
        s.end   = juce::jlimit<juce::int64> (s.start, total, end);
        if (s.length() <= 0)
            s = { 0, total };
        return s;
    }
};

/** A decoded audio file. Immutable once published. */
struct AudioClip
{
    juce::AudioBuffer<float> audio;
    double       sampleRate = 44100.0;
    juce::File   file;

    juce::int64 length() const        { return audio.getNumSamples(); }
    double      durationSeconds() const { return sampleRate > 0 ? (double) length() / sampleRate : 0.0; }
};

} // namespace kene
