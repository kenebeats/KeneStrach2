#include "ExportManager.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace kene
{

juce::AudioBuffer<float> ExportManager::mix (const juce::AudioBuffer<float>& source, Selection selection,
                                             const juce::AudioBuffer<float>& wet, float dryWet,
                                             const ExportOptions& options)
{
    const auto sel = selection.clampedTo (source.getNumSamples());
    const int channels = juce::jmin (source.getNumChannels(), wet.getNumChannels());
    const int selLength = (int) juce::jmin (sel.length(), (juce::int64) wet.getNumSamples());
    const int outLength = options.fullFile ? source.getNumSamples() : selLength;
    const int selOffset = options.fullFile ? (int) sel.start : 0;
    const float w = juce::jlimit (0.0f, 1.0f, dryWet);

    juce::AudioBuffer<float> out (channels, outLength);

    for (int ch = 0; ch < channels; ++ch)
    {
        out.copyFrom (ch, 0, source, ch, options.fullFile ? 0 : (int) sel.start, outLength);

        auto* d = out.getWritePointer (ch) + selOffset;
        const auto* s = wet.getReadPointer (ch);

        for (int i = 0; i < selLength; ++i)
            d[i] += (s[i] - d[i]) * w;
    }

    if (options.normalize)
    {
        const float peak = out.getMagnitude (0, outLength);

        if (peak > 1.0e-5f)
            out.applyGain (juce::Decibels::decibelsToGain (-0.3f) / peak);
    }

    return out;
}

juce::String ExportManager::writeWav (const juce::File& target, const juce::AudioBuffer<float>& audio,
                                      double sampleRate, int bitDepth)
{
    if (audio.getNumSamples() == 0 || audio.getNumChannels() == 0)
        return "There is no audio to export.";

    if (bitDepth != 16 && bitDepth != 24 && bitDepth != 32)
        return "Unsupported bit depth.";

    if (target.isDirectory())
        return "The target is a folder.";

    if (auto result = target.getParentDirectory().createDirectory(); result.failed())
        return result.getErrorMessage();

    // Write next to the target and swap at the end so a failure never leaves half a file.
    juce::TemporaryFile temp (target);

    {
        std::unique_ptr<juce::OutputStream> stream = temp.getFile().createOutputStream();

        if (stream == nullptr)
            return "Cannot write to " + target.getParentDirectory().getFullPathName();

        juce::WavAudioFormat wav;
        const auto options = juce::AudioFormatWriterOptions()
                                 .withSampleRate (sampleRate)
                                 .withNumChannels (audio.getNumChannels())
                                 .withBitsPerSample (bitDepth)
                                 .withSampleFormat (bitDepth == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                   : juce::AudioFormatWriterOptions::SampleFormat::integral);

        auto writer = wav.createWriterFor (stream, options);

        if (writer == nullptr)
            return "Could not create a WAV writer for this format.";

        // Integer formats must not wrap.
        juce::AudioBuffer<float> safe (audio);

        if (bitDepth != 32)
            for (int ch = 0; ch < safe.getNumChannels(); ++ch)
                juce::FloatVectorOperations::clip (safe.getWritePointer (ch), safe.getReadPointer (ch),
                                                   -1.0f, 1.0f, safe.getNumSamples());

        if (! writer->writeFromAudioSampleBuffer (safe, 0, safe.getNumSamples()) || ! writer->flush())
            return "Writing failed (is the disk full?).";
    }

    if (! temp.overwriteTargetFileWithTemporary())
        return "Could not replace " + target.getFileName() + " (is it open elsewhere?).";

    return {};
}

} // namespace kene
