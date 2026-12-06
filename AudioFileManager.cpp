#include "AudioFileManager.h"

#include <cmath>

namespace kene
{

bool AudioFileManager::isSupported (const juce::File& file)
{
    return file.hasFileExtension ("wav;mp3;aif;aiff");
}

AudioFileManager::Result AudioFileManager::load (const juce::File& file)
{
    if (! file.existsAsFile())
        return { nullptr, "File not found: " + file.getFileName() };

    if (! isSupported (file))
        return { nullptr, "Unsupported file type. Use WAV, MP3 or AIFF." };

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
        return { nullptr, "Could not decode " + file.getFileName() };

    const auto length   = reader->lengthInSamples;
    const auto channels = (int) reader->numChannels;
    const auto rate     = reader->sampleRate;

    if (length <= 0 || channels <= 0 || rate < 4000.0 || rate > 768000.0)
        return { nullptr, "The file contains no usable audio." };

    if (channels > kMaxChannels)
        return { nullptr, "Too many channels (maximum " + juce::String (kMaxChannels) + ")." };

    if ((double) length / rate > kMaxSeconds)
        return { nullptr, "File is too long (maximum 10 minutes)." };

    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = rate;
    clip->file = file;
    clip->audio.setSize (channels, (int) length);
    clip->audio.clear();

    if (! reader->read (&clip->audio, 0, (int) length, 0, true, true))
        return { nullptr, "Error while reading " + file.getFileName() };

    // Float files may carry NaN/Inf or absurd values; keep them out of the DSP.
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* data = clip->audio.getWritePointer (ch);

        for (int i = 0; i < (int) length; ++i)
            data[i] = std::isfinite (data[i]) ? juce::jlimit (-8.0f, 8.0f, data[i]) : 0.0f;
    }

    return { clip, {} };
}

} // namespace kene
