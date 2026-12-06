#include "ScratchEngine.h"

#include "Resampler.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace kene
{
namespace
{
    constexpr double pi = juce::MathConstants<double>::pi;

    /** SplitMix64: tiny, and identical on every compiler (needed for recall). */
    struct Rng
    {
        juce::uint64 state;

        juce::uint64 next()
        {
            juce::uint64 z = (state += 0x9e3779b97f4a7c15ULL);
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
            return z ^ (z >> 31);
        }

        double uniform()                      { return (double) (next() >> 11) / 9007199254740992.0; }
        double range (double a, double b)     { return a + (b - a) * uniform(); }
        int    below (int n)                  { return (int) (uniform() * n); }
        bool   chance (double p)              { return uniform() < p; }
    };

    enum class Curve { hand, linear, soft, spinback };

    struct Gate
    {
        enum Type { open, cutEnd, cutStart, cutMiddle, closed, chop };
        Type   type  = open;
        int    count = 1;      // number of on/off cycles for chop
        double duty  = 0.5;    // open fraction of each cycle
    };

    /** One movement of the record. Positions are seconds relative to the anchor. */
    struct Stroke
    {
        double duration;       // relative weight inside the cell
        double from, to;
        Curve  curve;
        Gate   gate;
    };

    double shape (Curve c, double v)
    {
        switch (c)
        {
            case Curve::hand:     return 0.5 - 0.5 * std::cos (pi * v);
            case Curve::soft:     return 0.5 * v + 0.5 * (0.5 - 0.5 * std::cos (pi * v));
            case Curve::spinback: return 1.0 - std::pow (1.0 - v, 2.2);
            case Curve::linear:   break;
        }
        return v;
    }

    bool gateOpen (const Gate& g, double v)
    {
        switch (g.type)
        {
            case Gate::open:      return true;
            case Gate::cutEnd:    return v < 0.78;
            case Gate::cutStart:  return v > 0.22;
            case Gate::cutMiddle: return v < 0.43 || v > 0.57;
            case Gate::closed:    return false;
            case Gate::chop:      { const double x = v * g.count; return (x - std::floor (x)) < g.duty; }
        }
        return true;
    }

    /** Builds the strokes for one cell. cell = cell duration in seconds. */
    std::vector<Stroke> makeGesture (ScratchMode mode, double cell, double beat, double rate,
                                     double var, Rng& rng)
    {
        std::vector<Stroke> s;
        const Gate open;

        // Jitter factor around 1 whose width follows Variation.
        auto wobble = [&] (double width) { return 1.0 + var * rng.range (-width, width); };

        // Forward + back pair; d is the record distance in seconds.
        auto pair = [&] (double weight, double d, Gate forward, Gate back, Curve curve)
        {
            const double split = 0.5 * wobble (0.3);
            s.push_back ({ weight * split,         0.0, d,   curve, forward });
            s.push_back ({ weight * (1.0 - split), d,   0.0, curve, back });
        };

        switch (mode)
        {
            case ScratchMode::baby:
            {
                const int pairs = juce::jmax (1, 2 + (var > 0.01 ? rng.below (3) - 1 : 0));
                for (int i = 0; i < pairs; ++i)
                    pair (1.0, cell / (2 * pairs) * rate * 1.4 * wobble (0.45), open, open, Curve::hand);
                break;
            }

            case ScratchMode::dj:
            {
                const int pairs = 2;
                const double d = cell / (2 * pairs) * rate * 1.5;
                const int choices = 1 + (int) std::floor (var * 4.999);

                for (int i = 0; i < pairs; ++i)
                {
                    const double dist = d * wobble (0.5);

                    switch (rng.below (choices))
                    {
                        case 0:  pair (1.0, dist, { Gate::cutEnd }, { Gate::cutStart }, Curve::hand); break;   // chirp
                        case 1:  pair (1.0, dist, { Gate::cutMiddle }, { Gate::cutMiddle }, Curve::hand); break; // flare
                        case 2:  pair (1.0, dist, open, { Gate::closed }, Curve::hand); break;                  // forwards
                        case 3:                                                                                 // tear
                            s.push_back ({ 0.5, 0.0, dist, Curve::hand, open });
                            s.push_back ({ 0.25, dist, dist * 0.5, Curve::hand, open });
                            s.push_back ({ 0.25, dist * 0.5, 0.0, Curve::hand, open });
                            break;
                        default: pair (1.0, dist, open, open, Curve::hand); break;                              // baby
                    }
                }
                break;
            }

            case ScratchMode::vocal:
            {
                // Slow, gentle strokes that keep syllables recognisable.
                const double d = cell * 0.3 * rate * wobble (0.35);
                pair (0.55, d, open, rng.chance (0.5 * var) ? Gate { Gate::closed } : open, Curve::soft);
                s.push_back ({ 0.45, 0.0, d * 1.3 * wobble (0.25), Curve::soft, { Gate::cutEnd } });
                break;
            }

            case ScratchMode::backspin:
            {
                const double lead = 0.2 * cell;
                const double spin = cell - lead;
                const double startSpeed = rng.range (3.5 - var, 3.5 + 2.0 * var) * rate;   // x realtime
                s.push_back ({ 0.2, 0.0, lead, Curve::linear, open });
                s.push_back ({ 0.8, lead, lead - startSpeed * spin / 2.2, Curve::spinback, open });
                break;
            }

            case ScratchMode::transformer:
            {
                const int perBeat = var < 0.34 ? 4 : 3 + rng.below (3) + (rng.chance (var * 0.5) ? 2 : 0);
                const Gate chop { Gate::chop, juce::jmax (3, (int) std::lround (perBeat * cell / beat)),
                                  juce::jlimit (0.25, 0.75, 0.5 * wobble (0.4)) };
                const double d = cell * 0.9 * rate;

                if (rng.chance (var * 0.6))
                {
                    Gate half = chop;
                    half.count = juce::jmax (2, chop.count / 2);
                    pair (1.0, d * 0.5, half, half, Curve::soft);
                }
                else
                {
                    s.push_back ({ 1.0, 0.0, d, Curve::linear, chop });
                }
                break;
            }

            case ScratchMode::crab:
            {
                const double d = cell * 0.4 * rate * wobble (0.35);
                const int clicks = 4 - (rng.chance (var * 0.5) ? 1 : 0);
                const Gate f { Gate::chop, clicks, 0.55 };
                const Gate b { Gate::chop, juce::jmax (2, clicks - (rng.chance (var) ? 1 : 0)), 0.55 };
                pair (1.0, d, f, b, Curve::soft);
                break;
            }

            case ScratchMode::reverse:
            {
                const int repeats = 1 + (rng.chance (var * 0.7) ? 1 + rng.below (2) : 0);
                const double d = cell / repeats * rate * wobble (0.4);
                for (int i = 0; i < repeats; ++i)
                    s.push_back ({ 1.0, d, 0.0, Curve::linear, open });
                break;
            }

            case ScratchMode::random:
            case ScratchMode::count:
                break;
        }

        if (s.empty())
            s.push_back ({ 1.0, 0.0, cell, Curve::linear, open });

        return s;
    }

    /** Picks the source position a gesture is built around (selection-relative samples). */
    double chooseAnchor (double cellStart, double cellLength, juce::int64 length,
                         const std::vector<double>& onsets, ScratchMode mode, double var, Rng& rng)
    {
        const bool jump = rng.chance (var * (mode == ScratchMode::vocal ? 0.6 : 0.4));

        if (mode == ScratchMode::backspin)
            return cellStart;

        if (! onsets.empty())
        {
            if (jump)
                return onsets[(size_t) rng.below ((int) onsets.size())];

            auto nearest = onsets.front();
            for (double o : onsets)
                if (std::abs (o - cellStart) < std::abs (nearest - cellStart))
                    nearest = o;

            if (mode == ScratchMode::vocal || std::abs (nearest - cellStart) <= cellLength)
                return nearest;
        }

        if (jump)
            return rng.uniform() * (double) length;

        return cellStart;
    }
}

juce::AudioBuffer<float> ScratchEngine::render (const juce::AudioBuffer<float>& source, double sampleRate,
                                                Selection selection, const ScratchSettings& settings,
                                                const AnalysisResult* analysis, juce::uint64 seed)
{
    const auto sel = selection.clampedTo (source.getNumSamples());
    const auto length = sel.length();
    const int numChannels = juce::jmin (kMaxChannels, source.getNumChannels());

    juce::AudioBuffer<float> out (numChannels, (int) length);

    for (int ch = 0; ch < numChannels; ++ch)
        out.copyFrom (ch, 0, source, ch, (int) sel.start, (int) length);

    const double amount = juce::jlimit (0.0, 1.0, (double) settings.amount);

    if (amount <= 0.0 || length < 32 || sampleRate <= 0)
        return out;

    const double speed = juce::jlimit (0.25, 4.0, (double) settings.speed);
    const double var = juce::jlimit (0.0, 1.0, (double) settings.variation);
    const double beat = settings.bpm > 0 ? 60.0 / settings.bpm : 0.6;
    const double rate = std::sqrt (speed);

    // Timeline grid: one cell per beat at 1x (Backspin needs two).
    const double cellBeats = settings.mode == ScratchMode::backspin ? 2.0 : 1.0;
    const double cellSamples = juce::jmax (0.05 * sampleRate, beat * cellBeats / speed * sampleRate);
    int numCells = juce::jmax (1, (int) std::floor ((double) length / cellSamples + 0.5));

    auto cellStartOf = [&] (int i)
    {
        return i >= numCells ? length : juce::jmin (length, (juce::int64) std::llround (i * cellSamples));
    };

    // Choose which cells are scratched. Priorities depend only on seed + index,
    // so raising Amount adds scratches without moving the existing ones.
    std::vector<std::pair<juce::uint64, int>> priority;

    for (int i = 0; i < numCells; ++i)
    {
        Rng r { seed ^ (0xA24BAED4963EE407ULL * (juce::uint64) (i + 1)) };
        priority.push_back ({ r.next(), i });
    }

    std::sort (priority.begin(), priority.end());

    const int scratchedCount = juce::jlimit (1, numCells, (int) std::lround (amount * numCells));
    std::vector<char> scratched ((size_t) numCells, 0);

    for (int k = 0; k < scratchedCount; ++k)
        scratched[(size_t) priority[(size_t) k].second] = 1;

    std::vector<double> onsets;

    if (analysis != nullptr)
        for (auto t : analysis->transients)
            if (t >= sel.start && t < sel.end)
                onsets.push_back ((double) (t - sel.start));

    const auto edgeFade = (juce::int64) juce::jmax (1.0, 0.003 * sampleRate);
    const double gateStep = 1.0 / juce::jmax (1.0, 0.0015 * sampleRate);
    float frame[kMaxChannels] = {};

    for (int cell = 0; cell < numCells; ++cell)
    {
        if (! scratched[(size_t) cell])
            continue;

        const auto begin = cellStartOf (cell);
        const auto end = cellStartOf (cell + 1);
        const auto n = end - begin;

        if (n <= 1)
            continue;

        Rng rng { seed + 0x632BE59BD9B4E019ULL * (juce::uint64) (cell + 1) };

        auto mode = settings.mode;
        if (mode == ScratchMode::random || mode == ScratchMode::count)
            mode = static_cast<ScratchMode> (rng.below ((int) ScratchMode::random));

        const double cellSeconds = (double) n / sampleRate;
        auto strokes = makeGesture (mode, cellSeconds, beat, rate, var, rng);

        double totalWeight = 0.0, low = 0.0, high = 0.0;

        for (const auto& s : strokes)
        {
            totalWeight += s.duration;
            low  = juce::jmin (low,  s.from, s.to);
            high = juce::jmax (high, s.from, s.to);
        }

        // Fit the record travel inside the selection.
        const double span = (high - low) * sampleRate;
        const double scale = span > (double) (length - 1) ? (double) (length - 1) / span : 1.0;
        double anchor = chooseAnchor ((double) begin, (double) n, length, onsets, mode, var, rng);
        const double minAnchor = -low * sampleRate * scale;
        const double maxAnchor = (double) (length - 1) - high * sampleRate * scale;
        anchor = juce::jlimit (minAnchor, juce::jmax (minAnchor, maxAnchor), anchor);

        const bool previousScratched = cell > 0 && scratched[(size_t) (cell - 1)];
        const bool nextScratched = cell + 1 < numCells && scratched[(size_t) (cell + 1)];
        const auto fade = juce::jmin (edgeFade, n / 2);

        size_t index = 0;
        double strokeStart = 0.0;
        double strokeLength = strokes[0].duration / totalWeight * (double) n;
        double gate = gateOpen (strokes[0].gate, 0.0) ? 1.0 : 0.0;

        for (juce::int64 i = 0; i < n; ++i)
        {
            while ((double) i >= strokeStart + strokeLength && index + 1 < strokes.size())
            {
                strokeStart += strokeLength;
                strokeLength = strokes[++index].duration / totalWeight * (double) n;
            }

            const auto& s = strokes[index];
            const double v  = juce::jlimit (0.0, 1.0, ((double) i - strokeStart) / strokeLength);
            const double v2 = juce::jlimit (0.0, 1.0, ((double) i + 1.0 - strokeStart) / strokeLength);

            auto positionAt = [&] (double t)
            {
                return anchor + (s.from + (s.to - s.from) * shape (s.curve, t)) * sampleRate * scale;
            };

            const double pos = positionAt (v);
            const double velocity = positionAt (v2) - pos;

            SincInterpolator::read (source, sel.start, length,
                                    juce::jlimit (0.0, (double) (length - 1), pos),
                                    velocity, frame, numChannels);

            const double target = gateOpen (s.gate, v) ? 1.0 : 0.0;
            gate += juce::jlimit (-gateStep, gateStep, target - gate);

            // A nearly stationary record produces almost no signal.
            const double motion = juce::jmin (1.0, std::abs (velocity) / 0.2);

            double in = 1.0, outGain = 1.0;
            if (i < fade)       in      = (double) i / (double) fade;
            if (i >= n - fade)  outGain = (double) (n - 1 - i) / (double) fade;

            const double wet = in * outGain;
            // Next to untouched audio we crossfade; between two scratches we dip.
            double dry = 0.0;
            if (i < fade && ! previousScratched)   dry = 1.0 - in;
            if (i >= n - fade && ! nextScratched)  dry = juce::jmax (dry, 1.0 - outGain);

            const auto outIndex = (int) (begin + i);

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float original = source.getSample (ch, (int) (sel.start + begin + i));
                out.setSample (ch, outIndex, (float) (frame[ch] * gate * motion * wet + original * dry));
            }
        }
    }

    // Interpolation can overshoot slightly; never exceed full scale because of it.
    float sourcePeak = 0.0f;

    for (int ch = 0; ch < numChannels; ++ch)
        sourcePeak = juce::jmax (sourcePeak, source.getMagnitude (ch, (int) sel.start, (int) length));

    const float limit = juce::jmax (0.999f, sourcePeak);
    const float peak = out.getMagnitude (0, (int) length);

    if (peak > limit)
        out.applyGain (limit / peak);

    return out;
}

} // namespace kene
