#include "AudioAnalyzer.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>

namespace kene
{

double AnalysisResult::silenceSeconds (double sampleRate) const
{
    juce::int64 total = 0;

    for (const auto& s : silences)
        total += s.length();

    return sampleRate > 0 ? (double) total / sampleRate : 0.0;
}

namespace
{
    float toDb (double linear)
    {
        return (float) juce::Decibels::gainToDecibels (linear, -100.0);
    }

    void measureLevels (const juce::AudioBuffer<float>& audio, Selection r, AnalysisResult& out)
    {
        double peak = 0.0, sumSquares = 0.0;

        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            const auto* d = audio.getReadPointer (ch);

            for (auto i = r.start; i < r.end; ++i)
            {
                peak = juce::jmax (peak, (double) std::abs (d[i]));
                sumSquares += (double) d[i] * d[i];
            }
        }

        const double count = (double) std::max (juce::int64 (1), r.length() * audio.getNumChannels());
        out.peakDb = toDb (peak);
        out.rmsDb  = toDb (std::sqrt (sumSquares / count));
    }

    void findSilences (const juce::AudioBuffer<float>& audio, double sr, Selection r, AnalysisResult& out)
    {
        const auto window = (juce::int64) juce::jmax (1.0, sr * 0.01);
        const auto minLength = (juce::int64) (sr * 0.1);
        const double threshold = juce::Decibels::decibelsToGain ((double) juce::jlimit (-60.0f, -35.0f, out.peakDb - 40.0f));
        juce::int64 runStart = -1;

        auto closeRun = [&] (juce::int64 end)
        {
            if (runStart >= 0 && end - runStart >= minLength)
                out.silences.push_back ({ runStart, end });
            runStart = -1;
        };

        for (auto pos = r.start; pos < r.end; pos += window)
        {
            const auto n = juce::jmin (window, r.end - pos);
            double sum = 0.0;

            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            {
                const auto* d = audio.getReadPointer (ch);
                for (juce::int64 i = 0; i < n; ++i)
                    sum += (double) d[pos + i] * d[pos + i];
            }

            const double rms = std::sqrt (sum / (double) (n * audio.getNumChannels()));

            if (rms < threshold) { if (runStart < 0) runStart = pos; }
            else                 closeRun (pos);
        }

        closeRun (r.end);
    }

    /** Log-compressed spectral flux of the loudest channel. */
    std::vector<float> onsetEnvelope (const juce::AudioBuffer<float>& audio, Selection r, int order, int hop)
    {
        int channel = 0;
        float best = -1.0f;

        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            const float level = audio.getRMSLevel (ch, (int) r.start, (int) r.length());
            if (level > best) { best = level; channel = ch; }
        }

        const int size = 1 << order;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::hann, false);

        std::vector<float> data ((size_t) size * 2), previous ((size_t) size / 2, 0.0f), flux;
        const auto* src = audio.getReadPointer (channel);

        // Frame f is centred on r.start + f * hop.
        for (juce::int64 centre = 0; centre < r.length(); centre += hop)
        {
            std::fill (data.begin(), data.end(), 0.0f);

            for (int i = 0; i < size; ++i)
            {
                const auto p = centre - size / 2 + i;
                if (p >= 0 && p < r.length())
                    data[(size_t) i] = src[r.start + p];
            }

            // A window running past the end sees a cut-off that is not an onset.
            if (centre > 0 && centre + size / 2 > r.length())
            {
                flux.push_back (0.0f);
                continue;
            }

            window.multiplyWithWindowingTable (data.data(), (size_t) size);
            fft.performFrequencyOnlyForwardTransform (data.data(), true);

            float sum = 0.0f;

            for (int bin = 0; bin < size / 2; ++bin)
            {
                const float m = std::log1p (data[(size_t) bin]);
                sum += juce::jmax (0.0f, m - previous[(size_t) bin]);
                previous[(size_t) bin] = m;
            }

            flux.push_back (sum);
        }

        return flux;
    }

    /** Moves an onset estimate to the steepest energy rise nearby. */
    juce::int64 refineOnset (const juce::AudioBuffer<float>& audio, Selection r, juce::int64 estimate, double sr)
    {
        const auto step  = (juce::int64) juce::jmax (1.0, sr * 0.002);
        const auto reach = (juce::int64) (sr * 0.02);

        auto energy = [&] (juce::int64 from)
        {
            double sum = 0.0;
            const auto a = juce::jlimit (r.start, r.end, from);
            const auto b = juce::jlimit (r.start, r.end, from + step);

            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
                for (auto i = a; i < b; ++i)
                    sum += (double) audio.getSample (ch, (int) i) * audio.getSample (ch, (int) i);

            return sum;
        };

        juce::int64 bestPos = estimate;
        double bestRise = 0.0;

        for (auto p = estimate - reach; p <= estimate + reach; p += step)
        {
            const double rise = energy (p) - energy (p - step);
            if (rise > bestRise) { bestRise = rise; bestPos = p; }
        }

        return juce::jlimit (r.start, r.end - 1, bestPos);
    }

    void findTransients (const juce::AudioBuffer<float>& audio, double sr, Selection r,
                         const std::vector<float>& flux, int hop, AnalysisResult& out)
    {
        const int n = (int) flux.size();
        if (n < 3 || out.peakDb < -70.0f)
            return;

        const float maximum = *std::max_element (flux.begin(), flux.end());
        if (maximum <= 1.0e-4f)
            return;

        const int context = juce::jmax (4, (int) (0.1 * sr / hop));
        const auto minGap = (juce::int64) (0.05 * sr);
        std::vector<float> local;

        for (int i = 0; i < n; ++i)
        {
            const int a = juce::jmax (0, i - context);
            const int b = juce::jmin (n, i + context + 1);
            local.assign (flux.begin() + a, flux.begin() + b);
            std::nth_element (local.begin(), local.begin() + local.size() / 2, local.end());

            const float threshold = local[local.size() / 2] * 1.5f + 0.12f * maximum;

            if (flux[(size_t) i] < threshold)
                continue;

            bool isPeak = true;
            for (int j = juce::jmax (0, i - 3); j <= juce::jmin (n - 1, i + 3); ++j)
                if (flux[(size_t) j] > flux[(size_t) i])
                    isPeak = false;

            if (! isPeak)
                continue;

            const auto position = refineOnset (audio, r, r.start + (juce::int64) i * hop, sr);

            if (out.transients.empty() || position - out.transients.back() >= minGap)
                out.transients.push_back (position);
        }
    }

    void estimateTempo (const std::vector<float>& flux, double frameRate, AnalysisResult& out)
    {
        const int n = (int) flux.size();

        // Fewer than ~4 seconds does not hold enough beats for a meaningful answer.
        if (n / frameRate < 4.0)
            return;

        double mean = 0.0;
        for (float v : flux) mean += v;
        mean /= n;

        std::vector<double> x ((size_t) n);
        for (int i = 0; i < n; ++i)
            x[(size_t) i] = flux[(size_t) i] - mean;

        auto correlation = [&] (int lag)
        {
            double sum = 0.0;
            for (int i = lag; i < n; ++i)
                sum += x[(size_t) i] * x[(size_t) (i - lag)];
            return sum / juce::jmax (1, n - lag);
        };

        const double zero = correlation (0);
        if (zero <= 1.0e-9)
            return;

        const int minLag = juce::jmax (2, (int) std::floor (frameRate * 60.0 / 180.0));
        const int maxLag = juce::jmin (n / 2, (int) std::ceil (frameRate * 60.0 / 70.0));
        int bestLag = 0;
        double bestScore = 0.0;

        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            const double bpm = 60.0 * frameRate / lag;
            const double octaves = std::log2 (bpm / 120.0);
            const double prior = std::exp (-0.5 * octaves * octaves / 0.8);
            const double score = (correlation (lag) + 0.5 * correlation (juce::jmin (n - 1, lag * 2))) * prior;

            if (score > bestScore) { bestScore = score; bestLag = lag; }
        }

        if (bestLag == 0)
            return;

        // Take the strongest lag next to the winner, then interpolate between frames.
        for (int lag : { bestLag - 1, bestLag + 1 })
            if (correlation (lag) > correlation (bestLag))
                bestLag = lag;

        const double y0 = correlation (bestLag - 1), y1 = correlation (bestLag), y2 = correlation (bestLag + 1);
        const double denom = y0 - 2.0 * y1 + y2;
        const double shift = std::abs (denom) > 1.0e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (y0 - y2) / denom) : 0.0;
        const float confidence = (float) juce::jlimit (0.0, 1.0, y1 / zero);

        if (confidence < 0.1f)
            return;

        out.bpm = std::round (60.0 * frameRate / (bestLag + shift) * 10.0) / 10.0;
        out.bpmConfidence = confidence;
    }
}

AnalysisResult AudioAnalyzer::analyze (const juce::AudioBuffer<float>& audio, double sampleRate,
                                       Selection range, bool detectBpm)
{
    AnalysisResult result;
    result.bpmRequested = detectBpm;

    if (audio.getNumChannels() == 0 || audio.getNumSamples() == 0 || sampleRate <= 0)
        return result;

    const auto r = range.clampedTo (audio.getNumSamples());
    result.range = r;

    measureLevels (audio, r, result);
    findSilences (audio, sampleRate, r, result);

    const int order = sampleRate > 50000.0 ? (sampleRate > 100000.0 ? 12 : 11) : 10;
    const int hop = (1 << order) / 4;
    const auto flux = onsetEnvelope (audio, r, order, hop);

    findTransients (audio, sampleRate, r, flux, hop, result);

    if (detectBpm && result.peakDb > -70.0f)
        estimateTempo (flux, sampleRate / hop, result);

    return result;
}

} // namespace kene
