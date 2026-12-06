#include "PluginProcessor.h"
#include "Resampler.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// ---- allocation probe for the audio thread (glibc only) ----------------------
#if defined(__GLIBC__)
extern "C" void* __libc_malloc (size_t);
extern "C" void* __libc_calloc (size_t, size_t);
extern "C" void* __libc_realloc (void*, size_t);
extern "C" void  __libc_free (void*);
static thread_local bool probing = false;
static std::atomic<int> audioThreadHeapCalls { 0 };
static void note() { if (probing) ++audioThreadHeapCalls; }
extern "C" void* malloc (size_t n)            { note(); return __libc_malloc (n); }
extern "C" void* calloc (size_t n, size_t s)  { note(); return __libc_calloc (n, s); }
extern "C" void* realloc (void* p, size_t n)  { note(); return __libc_realloc (p, n); }
extern "C" void  free (void* p)               { if (p != nullptr) note(); __libc_free (p); }
#endif

using namespace kene;

static int failures = 0, checks = 0;

#define CHECK(condition) \
    do { ++checks; if (! (condition)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition); } } while (false)

static constexpr double pi = 3.14159265358979323846;

/** Drum-like bursts every half second (120 BPM) over a quiet two-tone bed. */
static juce::AudioBuffer<float> makeMusic (double sr, double seconds, int channels, double bpm = 120.0)
{
    juce::AudioBuffer<float> b (channels, (int) (sr * seconds));
    juce::Random random (7);
    const int period = (int) std::llround (sr * 60.0 / bpm);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / sr;
        const double sinceHit = (i % period) / sr;
        const double hit = std::exp (-sinceHit * 30.0) * (random.nextFloat() * 2.0 - 1.0) * 0.6;
        const double bed = 0.12 * std::sin (2 * pi * 220 * t) + 0.08 * std::sin (2 * pi * 523 * t);

        for (int ch = 0; ch < channels; ++ch)
            b.setSample (ch, i, (float) ((hit + bed) * (1.0 - 0.07 * ch)));
    }

    return b;
}

static bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return false;

    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        if (std::memcmp (a.getReadPointer (ch), b.getReadPointer (ch), sizeof (float) * (size_t) a.getNumSamples()) != 0)
            return false;

    return true;
}

static bool finite (const juce::AudioBuffer<float>& a)
{
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        for (int i = 0; i < a.getNumSamples(); ++i)
            if (! std::isfinite (a.getSample (ch, i)))
                return false;

    return true;
}

static double difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    double sum = 0;

    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        for (int i = 0; i < a.getNumSamples(); ++i)
            sum += std::pow (a.getSample (ch, i) - b.getSample (ch, i), 2.0);

    return std::sqrt (sum / juce::jmax (1, a.getNumSamples() * a.getNumChannels()));
}

static void testFiles (const juce::File& temp, const juce::File& fixtures)
{
    const auto music = makeMusic (44100, 2.0, 2);

    for (int bits : { 16, 24, 32 })
    {
        const auto file = temp.getChildFile ("round" + juce::String (bits) + ".wav");
        CHECK (ExportManager::writeWav (file, music, 44100, bits).isEmpty());
        const auto loaded = AudioFileManager::load (file);
        CHECK (loaded.clip != nullptr);

        if (loaded.clip == nullptr)
            continue;

        CHECK (loaded.clip->length() == music.getNumSamples());
        CHECK (loaded.clip->audio.getNumChannels() == 2);
        CHECK (difference (loaded.clip->audio, music) < (bits == 16 ? 1.0e-4 : 1.0e-6));
    }

    // AIFF
    {
        const auto file = temp.getChildFile ("test.aiff");
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        juce::AiffAudioFormat aiff;
        auto writer = aiff.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (48000)
                                                        .withNumChannels (2).withBitsPerSample (24));
        CHECK (writer != nullptr);
        writer->writeFromAudioSampleBuffer (music, 0, music.getNumSamples());
        writer.reset();
        const auto loaded = AudioFileManager::load (file);
        CHECK (loaded.clip != nullptr && loaded.clip->sampleRate == 48000.0 && loaded.clip->length() == music.getNumSamples());
    }

    // MP3
    {
        const auto loaded = AudioFileManager::load (fixtures.getChildFile ("tone_440.mp3"));
        CHECK (loaded.clip != nullptr);

        if (loaded.clip != nullptr)
        {
            CHECK (std::abs (loaded.clip->durationSeconds() - 1.5) < 0.1);
            CHECK (loaded.clip->audio.getRMSLevel (0, 10000, 30000) > 0.1f);
        }
    }

    // Multichannel and non-ASCII names
    {
        const auto six = makeMusic (48000, 0.5, 6);
        const auto file = temp.getChildFile (juce::String::fromUTF8 ("\xc3\x87ok kanall\xc4\xb1 \xc5\x9f" "ark\xc4\xb1.wav"));
        CHECK (ExportManager::writeWav (file, six, 48000, 24).isEmpty());
        const auto loaded = AudioFileManager::load (file);
        CHECK (loaded.clip != nullptr && loaded.clip->audio.getNumChannels() == 6 && difference (loaded.clip->audio, six) < 1.0e-5);
    }

    // Bad input
    const auto junk = temp.getChildFile ("junk.wav");
    junk.replaceWithText ("this is not audio");
    CHECK (AudioFileManager::load (junk).clip == nullptr);
    CHECK (AudioFileManager::load (junk).error.isNotEmpty());
    CHECK (AudioFileManager::load (temp.getChildFile ("missing.wav")).clip == nullptr);
    CHECK (AudioFileManager::load (temp.getChildFile ("notes.txt")).clip == nullptr);
}

static void testAnalyzer()
{
    const double sr = 44100;

    {
        juce::AudioBuffer<float> tone (1, (int) sr);
        for (int i = 0; i < tone.getNumSamples(); ++i)
            tone.setSample (0, i, (float) (0.5 * std::sin (2 * pi * 1000 * i / sr)));

        const auto a = AudioAnalyzer::analyze (tone, sr, {}, false);
        CHECK (std::abs (a.peakDb - -6.02f) < 0.1f);
        CHECK (std::abs (a.rmsDb - -9.03f) < 0.1f);
        CHECK (a.silences.empty());
        CHECK (a.transients.size() <= 1);
        CHECK (a.bpm == 0.0);
    }

    {
        // 1 s silence, burst at 1.0 s and 2.0 s, silence between them.
        juce::AudioBuffer<float> clicks (2, (int) (sr * 3));
        clicks.clear();
        juce::Random random (3);

        for (double at : { 1.0, 2.0 })
            for (int i = 0; i < 4000; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    clicks.setSample (ch, (int) (at * sr) + i, (float) ((random.nextFloat() - 0.5f) * std::exp (-i / 800.0)));

        const auto a = AudioAnalyzer::analyze (clicks, sr, {}, false);
        CHECK (a.transients.size() == 2);

        if (a.transients.size() == 2)
        {
            std::printf ("  transient positions: %.4f s, %.4f s (true 1.0, 2.0)\n", a.transients[0] / sr, a.transients[1] / sr);
            CHECK (std::abs (a.transients[0] / sr - 1.0) < 0.015);
            CHECK (std::abs (a.transients[1] / sr - 2.0) < 0.015);
        }

        CHECK (a.silences.size() == 3);
        CHECK (a.silenceSeconds (sr) > 2.5);
    }

    for (double bpm : { 90.0, 120.0, 128.0, 140.0 })
    {
        const auto a = AudioAnalyzer::analyze (makeMusic (sr, 12.0, 2, bpm), sr, {}, true);
        std::printf ("  tempo %.0f BPM -> %.1f (confidence %.2f)\n", bpm, a.bpm, a.bpmConfidence);
        CHECK (std::abs (a.bpm - bpm) < bpm * 0.02);
    }

    juce::AudioBuffer<float> silent (1, 44100);
    silent.clear();
    const auto a = AudioAnalyzer::analyze (silent, sr, {}, true);
    CHECK (a.peakDb <= -99.0f && a.transients.empty() && a.bpm == 0.0 && a.silences.size() == 1);
}

static void testEngine()
{
    const double sr = 44100;
    const auto music = makeMusic (sr, 4.0, 2);
    const auto analysis = AudioAnalyzer::analyze (music, sr, {}, false);
    const Selection whole { 0, music.getNumSamples() };
    const Selection part { 22050, 110250 };

    std::vector<juce::AudioBuffer<float>> results;

    for (int m = 0; m < (int) ScratchMode::count; ++m)
    {
        ScratchSettings s;
        s.mode = static_cast<ScratchMode> (m);

        const auto a = ScratchEngine::render (music, sr, whole, s, &analysis, 1234);
        const auto b = ScratchEngine::render (music, sr, whole, s, &analysis, 1234);
        const auto c = ScratchEngine::render (music, sr, whole, s, &analysis, 99999);
        CHECK (a.getNumSamples() == music.getNumSamples() && a.getNumChannels() == 2);
        CHECK (finite (a));
        CHECK (identical (a, b));
        CHECK (! identical (a, c));
        CHECK (difference (a, music) > 0.02);
        CHECK (a.getMagnitude (0, a.getNumSamples()) <= 1.0f);
        CHECK (a.getRMSLevel (0, 0, a.getNumSamples()) > 0.02f);
        results.push_back (a);

        const auto p = ScratchEngine::render (music, sr, part, s, &analysis, 5);
        CHECK (p.getNumSamples() == (int) part.length() && finite (p));

        // Extremes must stay stable.
        for (float speed : { 0.25f, 4.0f })
            for (float amount : { 0.01f, 1.0f })
            {
                s.speed = speed;
                s.amount = amount;
                s.variation = 1.0f;
                s.bpm = speed < 1.0f ? 70.0 : 180.0;
                CHECK (finite (ScratchEngine::render (music, sr, whole, s, &analysis, 77)));
                CHECK (finite (ScratchEngine::render (music, sr, { 100, 164 }, s, nullptr, 77)));
                CHECK (finite (ScratchEngine::render (music, sr, { 100, 3000 }, s, &analysis, 77)));
            }

        s = {};
        s.mode = static_cast<ScratchMode> (m);
        s.amount = 0.0f;
        const auto dry = ScratchEngine::render (music, sr, whole, s, &analysis, 1);
        CHECK (identical (dry, music));
    }

    // Every mode must sound different from every other one.
    for (size_t i = 0; i < results.size(); ++i)
        for (size_t j = i + 1; j < results.size(); ++j)
            CHECK (difference (results[i], results[j]) > 0.01);

    // More Amount changes more samples.
    auto changed = [&] (float amount)
    {
        ScratchSettings s;
        s.amount = amount;
        const auto r = ScratchEngine::render (music, sr, whole, s, &analysis, 42);
        int n = 0;
        for (int i = 0; i < r.getNumSamples(); ++i)
            n += std::abs (r.getSample (0, i) - music.getSample (0, i)) > 1.0e-6f ? 1 : 0;
        return (double) n / r.getNumSamples();
    };

    const double low = changed (0.2f), mid = changed (0.6f), high = changed (1.0f);
    std::printf ("  changed fraction at amount 20/60/100 %%: %.2f %.2f %.2f\n", low, mid, high);
    CHECK (low < mid && mid < high && high > 0.9);

    // Multichannel: channels keep their relationship (same record movement).
    const auto eight = makeMusic (sr, 1.0, 8);
    const auto r = ScratchEngine::render (eight, sr, { 0, eight.getNumSamples() }, {}, nullptr, 3);
    CHECK (r.getNumChannels() == 8);
    double error = 0;
    for (int i = 0; i < r.getNumSamples(); ++i)
        error = juce::jmax (error, (double) std::abs (r.getSample (7, i) - r.getSample (0, i) * (1.0f - 0.07f * 7)));
    CHECK (error < 1.0e-4);

    // Sample-rate conversion keeps pitch and level.
    juce::AudioBuffer<float> tone (1, 44100);
    for (int i = 0; i < 44100; ++i)
        tone.setSample (0, i, (float) std::sin (2 * pi * 1000 * i / 44100.0));
    const auto up = SincInterpolator::convertRate (tone, 44100, 96000);
    CHECK (up.getNumSamples() == 96000);
    double worst = 0;
    for (int i = 200; i < 95800; ++i)
        worst = juce::jmax (worst, std::abs (up.getSample (0, i) - std::sin (2 * pi * 1000 * i / 96000.0)));
    std::printf ("  44.1k -> 96k worst error on 1 kHz: %.5f\n", worst);
    CHECK (worst < 0.01);

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto minute = makeMusic (48000, 60.0, 2);
    ScratchSettings heavy;
    heavy.amount = 1.0f;
    heavy.mode = ScratchMode::backspin;
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    ScratchEngine::render (minute, 48000, { 0, minute.getNumSamples() }, heavy, nullptr, 8);
    std::printf ("  render 60 s stereo, worst case: %.0f ms\n", juce::Time::getMillisecondCounterHiRes() - t1);
    juce::ignoreUnused (t0);
}

static void testExportAndPresets (const juce::File& temp)
{
    const auto music = makeMusic (44100, 1.0, 2);
    const Selection sel { 1000, 21000 };
    juce::AudioBuffer<float> wet (2, (int) sel.length());
    wet.clear();

    ExportOptions options;
    const auto dryOnly = ExportManager::mix (music, sel, wet, 0.0f, options);
    CHECK (dryOnly.getNumSamples() == 20000);
    CHECK (dryOnly.getSample (0, 5) == music.getSample (0, 1005));
    const auto half = ExportManager::mix (music, sel, wet, 0.5f, options);
    CHECK (std::abs (half.getSample (1, 7) - 0.5f * music.getSample (1, 1007)) < 1.0e-6f);
    options.fullFile = true;
    const auto full = ExportManager::mix (music, sel, wet, 1.0f, options);
    CHECK (full.getNumSamples() == music.getNumSamples());
    CHECK (full.getSample (0, 999) == music.getSample (0, 999));
    CHECK (full.getSample (0, 1000) == 0.0f);
    CHECK (full.getSample (0, 21000) == music.getSample (0, 21000));
    options.normalize = true;
    const auto loud = ExportManager::mix (music, sel, wet, 1.0f, options);
    CHECK (std::abs (loud.getMagnitude (0, loud.getNumSamples()) - 0.96605f) < 1.0e-3f);
    CHECK (ExportManager::writeWav (temp, music, 44100, 24).isNotEmpty());

    PresetManager presets (temp.getChildFile ("presets"));
    const auto factoryCount = presets.presets().size();
    CHECK (factoryCount == 8);
    ScratchSettings s;
    s.mode = ScratchMode::crab;
    s.amount = 0.33f;
    CHECK (presets.save ("My / Preset", s, 0.7f).isEmpty());
    CHECK (presets.save ("Default", s, 0.7f).isNotEmpty());
    CHECK (presets.save ("   ", s, 0.7f).isNotEmpty());
    PresetManager again (temp.getChildFile ("presets"));
    const int index = again.indexOf ("My / Preset");
    CHECK (index >= 0);

    if (index >= 0)
    {
        const auto& p = again.presets()[(size_t) index];
        CHECK (p.settings.mode == ScratchMode::crab && std::abs (p.settings.amount - 0.33f) < 1.0e-5f && ! p.factory);
    }

    CHECK (! again.remove ("Default"));
    CHECK (again.remove ("My / Preset"));
    CHECK (again.presets().size() == factoryCount);
}

static void setParameter (KeneProcessor& p, const char* id, float value)
{
    auto* param = p.parameters.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

static juce::AudioBuffer<float> run (KeneProcessor& p, int samples, int channels = 2, int block = 512)
{
    juce::AudioBuffer<float> out (channels, samples);
    juce::AudioBuffer<float> chunk (channels, block);
    juce::MidiBuffer midi;

    for (int pos = 0; pos < samples; pos += block)
    {
        const int n = juce::jmin (block, samples - pos);
        chunk.setSize (channels, n, false, false, true);
        chunk.clear();
#if defined(__GLIBC__)
        probing = true;
        p.processBlock (chunk, midi);
        probing = false;
#else
        p.processBlock (chunk, midi);
#endif
        for (int ch = 0; ch < channels; ++ch)
            out.copyFrom (ch, pos, chunk, ch, 0, n);
    }

    return out;
}

static void testProcessor (const juce::File& temp)
{
    const auto source = temp.getChildFile ("source.wav");
    CHECK (ExportManager::writeWav (source, makeMusic (44100, 3.42, 2), 44100, 24).isEmpty());

    juce::MemoryBlock saved;
    juce::AudioBuffer<float> firstRender;

    {
        KeneProcessor p;
        p.setPlayConfigDetails (2, 2, 44100, 512);
        p.prepareToPlay (44100, 512);

        // Without a file everything is harmless and input passes through.
        p.generate();
        p.preview();
        juce::AudioBuffer<float> through = makeMusic (44100, 0.1, 2), original = through;
        juce::MidiBuffer midi;
        p.processBlock (through, midi);
        CHECK (identical (through, original));
        p.stopPlayback();
        CHECK (p.waitUntilIdle (5000));

        p.loadFile (source);
        CHECK (p.waitUntilIdle (10000));
        auto state = p.getUiState();
        CHECK (state.clip != nullptr);
        CHECK (state.selection.length() == state.clip->length());
        CHECK (state.render == nullptr);

        p.analyze();
        CHECK (p.waitUntilIdle (10000));
        CHECK (p.getUiState().analysis != nullptr);

        // Original playback reproduces the file.
        p.playOriginal();
        auto heard = run (p, 20000);
        double worst = 0;
        for (int i = 2000; i < 20000; ++i)
            worst = juce::jmax (worst, (double) std::abs (heard.getSample (0, i) - state.clip->audio.getSample (0, i)));
        CHECK (worst < 1.0e-5);
        CHECK (p.player.getProgress() > 0.1f);
        p.stopPlayback();
        run (p, 2048);
        CHECK (run (p, 2048).getMagnitude (0, 2048) == 0.0f);

        p.generate();
        CHECK (p.waitUntilIdle (20000));
        state = p.getUiState();
        CHECK (state.render != nullptr);
        firstRender = state.render->wet;

        // Preview = wet signal; A/B switches to the original.
        p.player.rewind();
        p.preview();
        heard = run (p, (int) state.clip->length() - 100);
        double wetError = 0, dryError = 0;
        for (int i = 2000; i < heard.getNumSamples() - 100; ++i)
        {
            wetError += std::abs (heard.getSample (0, i) - state.render->wet.getSample (0, i));
            dryError += std::abs (heard.getSample (0, i) - state.clip->audio.getSample (0, i));
        }
        CHECK (wetError / heard.getNumSamples() < 1.0e-5);
        CHECK (dryError / heard.getNumSamples() > 0.01);

        p.player.rewind();
        run (p, 2048);
        p.player.play (true);
        p.player.setProcessed (false);
        heard = run (p, 20000);
        CHECK (std::abs (heard.getSample (1, 15000) - state.clip->audio.getSample (1, 15000)) < 1.0e-5f);

        // Dry/Wet applies in real time, without re-rendering.
        p.player.rewind();
        run (p, 2048);
        setParameter (p, ParamIDs::dryWet, 50.0f);
        p.player.play (true);
        heard = run (p, 20000);
        const float expected = 0.5f * (state.clip->audio.getSample (0, 15000) + state.render->wet.getSample (0, 15000));
        CHECK (std::abs (heard.getSample (0, 15000) - expected) < 1.0e-5f);
        setParameter (p, ParamIDs::dryWet, 100.0f);
        CHECK (p.getUiState().render == state.render);

        // Playback stops at the end unless looping.
        run (p, (int) state.clip->length());
        CHECK (! p.player.isPlaying());
        p.player.setLooping (true);
        p.player.play (true);
        run (p, (int) state.clip->length() * 2);
        CHECK (p.player.isPlaying());
        p.player.setLooping (false);
        p.stopPlayback();

        // Parameter automation re-renders in the background while audio runs.
        p.player.play (true);
        p.player.setLooping (true);
        for (int i = 0; i < 40; ++i)
        {
            setParameter (p, ParamIDs::amount, (float) (20 + i));
            setParameter (p, ParamIDs::mode, (float) (i % 8));
            CHECK (finite (run (p, 4096)));
            juce::Thread::sleep (5);
        }
        p.player.setLooping (false);
        p.stopPlayback();
        CHECK (p.waitUntilIdle (20000));
        state = p.getUiState();
        CHECK (state.render->settings.mode == static_cast<ScratchMode> (39 % 8));
        CHECK (std::abs (state.render->settings.amount - 0.59f) < 1.0e-4f);

        // Regenerate gives a new variation.
        const auto before = state.render->wet;
        p.regenerate();
        CHECK (p.waitUntilIdle (20000));
        CHECK (! identical (before, p.getUiState().render->wet));

        // Selection
        p.setSelection ({ 44100, 88200 });
        CHECK (p.waitUntilIdle (20000));
        state = p.getUiState();
        CHECK (state.render != nullptr && state.render->wet.getNumSamples() == 44100);
        CHECK (state.analysis != nullptr && state.analysis->range == state.selection);

        // Export equals the render.
        const auto exported = temp.getChildFile ("out.wav");
        p.exportWav (exported);
        CHECK (p.waitUntilIdle (20000));
        const auto loaded = AudioFileManager::load (exported);
        CHECK (loaded.clip != nullptr);
        if (loaded.clip != nullptr)
            CHECK (difference (loaded.clip->audio, p.getUiState().render->wet) < 1.0e-5);
        CHECK (! p.getUiState().messageIsError);

        // The source is never overwritten.
        const auto size = source.getSize();
        p.exportWav (source);
        CHECK (p.waitUntilIdle (20000));
        CHECK (p.getUiState().messageIsError && source.getSize() == size);

        // A broken file keeps the previous one.
        const auto junk = temp.getChildFile ("junk.wav");
        junk.replaceWithText ("nope");
        const auto clip = p.getUiState().clip;
        p.loadFile (junk);
        CHECK (p.waitUntilIdle (10000));
        CHECK (p.getUiState().clip == clip && p.getUiState().messageIsError);

        // Other host sample rates keep working.
        for (double rate : { 48000.0, 96000.0, 192000.0 })
        {
            p.prepareToPlay (rate, 64);
            CHECK (p.waitUntilIdle (20000));
            p.player.rewind();
            p.preview();
            const auto out = run (p, (int) (rate * 1.2), 2, 64);
            CHECK (finite (out) && out.getMagnitude (0, out.getNumSamples()) > 0.05f);
            CHECK (! p.player.isPlaying());          // 1 s selection has ended
            CHECK (out.getMagnitude ((int) (rate * 1.05), (int) (rate * 0.1)) == 0.0f);
        }

        // Presets drive the parameters.
        p.applyPreset (p.presets.presets()[4]);
        CHECK (p.currentSettings (0).mode == ScratchMode::transformer);
        CHECK (p.waitUntilIdle (20000));
        firstRender = p.getUiState().render->wet;
        p.getStateInformation (saved);
    }

    {
        // Project reload gives the identical scratch.
        KeneProcessor p;
        p.prepareToPlay (44100, 512);
        p.setStateInformation (saved.getData(), (int) saved.getSize());
        CHECK (p.waitUntilIdle (20000));
        const auto state = p.getUiState();
        CHECK (state.clip != nullptr && state.selection == Selection ({ 44100, 88200 }));
        CHECK (state.presetName == "Transformer Gate");
        CHECK (state.render != nullptr && identical (state.render->wet, firstRender));

        juce::MemoryBlock again;
        p.getStateInformation (again);
        CHECK (again.getSize() == saved.getSize());
    }

    {
        // A moved file is reported and the project keeps its path.
        source.deleteFile();
        KeneProcessor p;
        p.setStateInformation (saved.getData(), (int) saved.getSize());
        CHECK (p.waitUntilIdle (10000));
        CHECK (p.getUiState().clip == nullptr && p.getUiState().messageIsError);
        juce::MemoryBlock again;
        p.getStateInformation (again);
        CHECK (again.getSize() == saved.getSize());

        p.setStateInformation ("garbage", 7);
        CHECK (p.waitUntilIdle (5000));
    }

    {
        // Mono and 8-channel buses.
        const auto multi = temp.getChildFile ("eight.wav");
        CHECK (ExportManager::writeWav (multi, makeMusic (44100, 1.0, 8), 44100, 24).isEmpty());

        for (int channels : { 1, 8 })
        {
            KeneProcessor p;
            const auto set = juce::AudioChannelSet::canonicalChannelSet (channels);
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (set);
            layout.outputBuses.add (set);
            CHECK (p.setBusesLayout (layout));
            p.prepareToPlay (44100, 256);
            p.loadFile (multi);
            p.preview();
            CHECK (p.waitUntilIdle (20000));
            p.player.rewind();
            p.player.play (true);
            const auto out = run (p, 30000, channels, 256);

            for (int ch = 0; ch < channels; ++ch)
                CHECK (out.getMagnitude (ch, 0, out.getNumSamples()) > 0.05f);
        }
    }

    {
        // Destroying while busy must not crash or hang.
        const auto big = temp.getChildFile ("big.wav");
        CHECK (ExportManager::writeWav (big, makeMusic (44100, 20.0, 2), 44100, 16).isEmpty());

        for (int i = 0; i < 5; ++i)
        {
            KeneProcessor p;
            p.loadFile (big);
            p.generate();
            juce::Thread::sleep (i * 25);
        }
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto fixtures = juce::File (juce::String::fromUTF8 (argc > 1 ? argv[1] : KENE_FIXTURE_DIR));
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getNonexistentChildFile ("kene_tests", "");
    temp.createDirectory();

    std::printf ("files\n");       testFiles (temp, fixtures);
    std::printf ("analyzer\n");    testAnalyzer();
    std::printf ("engine\n");      testEngine();
    std::printf ("export\n");      testExportAndPresets (temp);
    std::printf ("processor\n");   testProcessor (temp);

#if defined(__GLIBC__)
    std::printf ("  heap calls inside processBlock: %d\n", audioThreadHeapCalls.load());
    CHECK (audioThreadHeapCalls.load() == 0);
#endif

    temp.deleteRecursively();
    std::printf ("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
