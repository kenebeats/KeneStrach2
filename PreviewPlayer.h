#pragma once

#include "Common.h"

#include <atomic>

namespace kene
{

/** Audio prepared for playback at the host sample rate. Immutable once published. */
struct PlaybackData
{
    juce::AudioBuffer<float> dry;     // original selection
    juce::AudioBuffer<float> wet;     // scratched selection, empty before Generate
    double sampleRate = 44100.0;
    juce::uint64 contentId = 0;       // changes when the file or selection changes
};

/** Real-time safe player: no locks that can block, no allocation, no file access.
    Old buffers are always released on the publishing (non-audio) thread. */
class PreviewPlayer
{
public:
    // ---- any non-audio thread ------------------------------------------------
    void publish (std::shared_ptr<const PlaybackData> data)
    {
        std::shared_ptr<const PlaybackData> old;

        {
            const juce::SpinLock::ScopedLockType sl (lock);
            old = std::move (incoming);
            incoming = std::move (data);
            hasIncoming = true;
        }
    }

    void play (bool processed)
    {
        processedSelected.store (processed);

        if (! playing.load() && progress.load() >= 0.999f)
            seek (0.0f);

        playing.store (true);
    }

    void stop()                          { playing.store (false); }
    void rewind()                        { playing.store (false); seek (0.0f); }
    void seek (float fraction)           { seekRequest.store (juce::jlimit (0.0f, 1.0f, fraction)); progress.store (juce::jlimit (0.0f, 1.0f, fraction)); }
    void setProcessed (bool processed)   { processedSelected.store (processed); }
    void setLooping (bool shouldLoop)    { looping.store (shouldLoop); }

    bool isPlaying() const               { return playing.load(); }
    bool isProcessedSelected() const     { return processedSelected.load(); }
    bool isLooping() const               { return looping.load(); }
    float getProgress() const            { return progress.load(); }

    // ---- audio thread --------------------------------------------------------
    void prepare (double sampleRate)
    {
        rampStep = (float) (1.0 / juce::jmax (1.0, sampleRate * 0.008));
        gain = 0.0f;
    }

    /** Adds the preview signal on top of the buffer. dryWet is 0..1. */
    void process (juce::AudioBuffer<float>& buffer, int numOutputs, float dryWet) noexcept
    {
        {
            const juce::SpinLock::ScopedTryLockType sl (lock);

            if (sl.isLocked() && hasIncoming)
            {
                const auto previousId = current != nullptr ? current->contentId : 0;
                const auto previousLength = current != nullptr ? current->dry.getNumSamples() : 0;
                const auto previousPosition = position;

                current.swap (incoming);       // the old buffer stays alive in "incoming"
                hasIncoming = false;
                gain = 0.0f;

                if (current == nullptr || current->contentId != previousId)
                {
                    // New material starts from the top. Stopping is the control
                    // side's job, so a "play" pressed just after a change survives.
                    position = 0;
                    progress.store (0.0f);
                }
                else if (previousLength > 0)
                {
                    position = (int) ((juce::int64) previousPosition * current->dry.getNumSamples() / previousLength);
                }
            }
        }

        if (current == nullptr)
            return;

        const int length = current->dry.getNumSamples();

        if (length <= 0)
            return;

        const float requested = seekRequest.exchange (-1.0f);

        if (requested >= 0.0f)
        {
            position = juce::jmin (length - 1, (int) (requested * (float) length));
            gain = 0.0f;
        }

        const bool wantPlay = playing.load();

        if (! wantPlay && gain <= 0.0f)
            return;

        const bool hasWet = current->wet.getNumSamples() == length
                            && current->wet.getNumChannels() == current->dry.getNumChannels();
        const float mixTarget = (hasWet && processedSelected.load()) ? juce::jlimit (0.0f, 1.0f, dryWet) : 0.0f;

        if (gain <= 0.0f)
            mix = mixTarget;

        const int sourceChannels = current->dry.getNumChannels();
        const int outputs = juce::jmin (numOutputs, buffer.getNumChannels(), kMaxChannels);

        for (int n = 0; n < buffer.getNumSamples(); ++n)
        {
            gain = juce::jlimit (0.0f, 1.0f, gain + (wantPlay ? rampStep : -rampStep));
            mix += juce::jlimit (-rampStep, rampStep, mixTarget - mix);

            if (! wantPlay && gain <= 0.0f)
                break;

            float edge = 1.0f;
            const int fromEnd = length - 1 - position;
            const int edgeLength = juce::jmin (64, length / 2);

            if (edgeLength > 0)
            {
                if (position < edgeLength) edge = (float) position / (float) edgeLength;
                if (fromEnd < edgeLength)  edge = (float) fromEnd / (float) edgeLength;
            }

            auto sampleOf = [&] (int ch)
            {
                const float d = current->dry.getReadPointer (ch)[position];
                return hasWet ? d + (current->wet.getReadPointer (ch)[position] - d) * mix : d;
            };

            for (int out = 0; out < outputs; ++out)
            {
                float value = 0.0f;

                if (outputs == 1 && sourceChannels >= 2)  value = 0.5f * (sampleOf (0) + sampleOf (1));
                else if (out < sourceChannels)            value = sampleOf (out);
                else if (sourceChannels == 1 && out < 2)  value = sampleOf (0);

                buffer.getWritePointer (out)[n] += value * gain * edge;
            }

            if (++position >= length)
            {
                position = 0;

                if (! looping.load())
                {
                    playing.store (false);
                    gain = 0.0f;
                    progress.store (1.0f);
                    return;
                }
            }
        }

        if (seekRequest.load() < 0.0f)
            progress.store ((float) position / (float) length);
    }

private:
    juce::SpinLock lock;
    std::shared_ptr<const PlaybackData> incoming, current;   // "current" is audio-thread only
    bool hasIncoming = false;

    std::atomic<bool> playing { false }, processedSelected { true }, looping { false };
    std::atomic<float> progress { 0.0f }, seekRequest { -1.0f };

    int position = 0;
    float gain = 0.0f, mix = 0.0f, rampStep = 0.002f;
};

} // namespace kene
