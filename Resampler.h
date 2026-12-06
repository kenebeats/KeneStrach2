#pragma once

#include "Common.h"

#include <array>
#include <cmath>

namespace kene
{

/** Windowed-sinc interpolation with a cutoff that follows the playback speed,
    so fast scratch strokes do not alias. Offline use only. */
class SincInterpolator
{
public:
    static constexpr int halfTaps = 16;

    /** Reads every channel of src[offset, offset + length) at fractional position pos. */
    static void read (const juce::AudioBuffer<float>& src, juce::int64 offset, juce::int64 length,
                      double pos, double speed, float* out, int numChannels)
    {
        const double cutoff = juce::jlimit (0.0625, 1.0, 1.0 / juce::jmax (1.0, std::abs (speed)));

        // Exact copy at unity speed and integer positions.
        if (cutoff >= 1.0 && pos == std::floor (pos))
        {
            const auto i = (juce::int64) pos;

            for (int ch = 0; ch < numChannels; ++ch)
                out[ch] = (i >= 0 && i < length) ? src.getSample (ch, (int) (offset + i)) : 0.0f;

            return;
        }

        const double reach = halfTaps / cutoff;
        const auto first = (juce::int64) std::ceil (pos - reach);
        const auto last  = (juce::int64) std::floor (pos + reach);

        double acc[kMaxChannels] = {};
        double weightSum = 0.0;
        const auto& table = Tables::get();

        for (auto i = first; i <= last; ++i)
        {
            const double d = (double) i - pos;
            const double w = table.sinc (std::abs (d) * cutoff) * table.window (std::abs (d) / reach);
            weightSum += w;

            if (i >= 0 && i < length)
                for (int ch = 0; ch < numChannels; ++ch)
                    acc[ch] += w * src.getReadPointer (ch)[offset + i];
        }

        const double norm = std::abs (weightSum) > 1.0e-9 ? 1.0 / weightSum : 0.0;

        for (int ch = 0; ch < numChannels; ++ch)
            out[ch] = (float) (acc[ch] * norm);
    }

    /** Whole-buffer sample rate conversion. */
    static juce::AudioBuffer<float> convertRate (const juce::AudioBuffer<float>& src, double fromRate, double toRate)
    {
        if (std::abs (fromRate - toRate) < 0.01 || src.getNumSamples() == 0)
            return src;

        const double ratio = fromRate / toRate;
        const int outLen = juce::jmax (1, (int) std::llround (src.getNumSamples() / ratio));
        const int numCh = src.getNumChannels();
        juce::AudioBuffer<float> out (numCh, outLen);
        float frame[kMaxChannels] = {};

        for (int n = 0; n < outLen; ++n)
        {
            read (src, 0, src.getNumSamples(), n * ratio, ratio, frame, numCh);

            for (int ch = 0; ch < numCh; ++ch)
                out.setSample (ch, n, frame[ch]);
        }

        return out;
    }

private:
    struct Tables
    {
        static constexpr int resolution = 512;
        std::array<float, halfTaps * resolution + 2> sincTable {};
        std::array<float, 2048 + 2> windowTable {};

        Tables()
        {
            const double pi = juce::MathConstants<double>::pi;

            for (size_t i = 0; i < sincTable.size(); ++i)
            {
                const double x = (double) i / resolution;
                const double s = std::sin (pi * x) / (pi * x);
                // Integer arguments are exactly zero so unity-speed reads stay exact.
                sincTable[i] = i == 0 ? 1.0f : (i % resolution == 0 ? 0.0f : (float) s);
            }

            for (size_t i = 0; i < windowTable.size(); ++i)
            {
                const double t = juce::jmin (1.0, (double) i / 2048.0);
                windowTable[i] = (float) (0.42 + 0.5 * std::cos (pi * t) + 0.08 * std::cos (2.0 * pi * t));
            }
        }

        static float lookup (const float* table, double index)
        {
            const auto i = (int) index;
            const auto f = (float) (index - i);
            return table[i] + f * (table[i + 1] - table[i]);
        }

        double sinc (double x) const   { return x >= halfTaps ? 0.0 : lookup (sincTable.data(), x * resolution); }
        double window (double t) const { return t >= 1.0 ? 0.0 : lookup (windowTable.data(), t * 2048.0); }

        static const Tables& get()
        {
            static const Tables t;
            return t;
        }
    };
};

} // namespace kene
