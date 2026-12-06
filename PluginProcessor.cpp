#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "Resampler.h"

namespace kene
{
namespace
{
    juce::String percentText (float v, int)   { return juce::String (juce::roundToInt (v)) + " %"; }
}

juce::AudioProcessorValueTreeState::ParameterLayout KeneProcessor::createLayout()
{
    using Float = juce::AudioParameterFloat;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const auto percent = juce::AudioParameterFloatAttributes()
                             .withStringFromValueFunction (percentText)
                             .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); });

    juce::NormalisableRange<float> speedRange (0.25f, 4.0f, 0.01f);
    speedRange.setSkewForCentre (1.0f);

    layout.add (std::make_unique<Float> (juce::ParameterID { ParamIDs::amount, 1 }, "Scratch Amount",
                                         juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, percent),
                std::make_unique<Float> (juce::ParameterID { ParamIDs::speed, 1 }, "Scratch Speed", speedRange, 1.0f,
                                         juce::AudioParameterFloatAttributes()
                                             .withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 1.0f || std::abs (v * 10.0f - std::round (v * 10.0f)) > 0.01f ? 2 : 1) + "x"; })
                                             .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); })),
                std::make_unique<Float> (juce::ParameterID { ParamIDs::variation, 1 }, "Variation",
                                         juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, percent),
                std::make_unique<Float> (juce::ParameterID { ParamIDs::dryWet, 1 }, "Dry / Wet",
                                         juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, percent),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ParamIDs::mode, 1 }, "Scratch Mode",
                                                              scratchModeNames(), 0));
    return layout;
}

KeneProcessor::KeneProcessor()
    : juce::AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                             .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("KENE worker"),
      parameters (*this, nullptr, "PARAMETERS", createLayout())
{
    amountValue    = parameters.getRawParameterValue (ParamIDs::amount);
    speedValue     = parameters.getRawParameterValue (ParamIDs::speed);
    variationValue = parameters.getRawParameterValue (ParamIDs::variation);
    dryWetValue    = parameters.getRawParameterValue (ParamIDs::dryWet);
    modeValue      = parameters.getRawParameterValue (ParamIDs::mode);

    state.presetName = "Default";
    seed = (juce::uint64) juce::Random::getSystemRandom().nextInt64() | 1u;

    startThread();
}

KeneProcessor::~KeneProcessor()
{
    signalThreadShouldExit();
    notify();
    stopThread (-1);   // wait for a running render or export to finish; never kill it
}

bool KeneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();

    if (out.isDisabled() || out.size() > 8)
        return false;

    return in.isDisabled() || in == out;
}

void KeneProcessor::prepareToPlay (double sampleRate, int)
{
    hostSampleRate.store (sampleRate > 0 ? sampleRate : 44100.0);
    player.prepare (hostSampleRate.load());
    notify();
}

void KeneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // The input passes through untouched; unused outputs are cleared.
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    player.process (buffer, getTotalNumOutputChannels(), dryWetValue->load() * 0.01f);
}

//==============================================================================
ScratchSettings KeneProcessor::currentSettings (double bpm) const
{
    ScratchSettings s;
    s.amount    = std::round (amountValue->load() * 10.0f) / 1000.0f;
    s.speed     = std::round (speedValue->load() * 100.0f) / 100.0f;
    s.variation = std::round (variationValue->load() * 10.0f) / 1000.0f;
    s.mode      = static_cast<ScratchMode> (juce::jlimit (0, (int) ScratchMode::count - 1, juce::roundToInt (modeValue->load())));
    s.bpm       = bpm;
    return s;
}

float KeneProcessor::currentDryWet() const   { return dryWetValue->load() * 0.01f; }

UiState KeneProcessor::getUiState() const
{
    const std::lock_guard<std::mutex> g (stateLock);
    auto copy = state;
    copy.busy = busy.load();
    return copy;
}

void KeneProcessor::setMessage (const juce::String& text, bool isError)
{
    const std::lock_guard<std::mutex> g (stateLock);
    state.message = text;
    state.messageIsError = isError;
}

void KeneProcessor::post (std::function<void()> job)
{
    {
        const std::lock_guard<std::mutex> g (stateLock);
        jobs.push_back (std::move (job));
    }

    notify();
}

void KeneProcessor::loadFile (const juce::File& file)
{
    requestLoad (file, {}, false);
}

void KeneProcessor::requestLoad (const juce::File& file, Selection selection, bool generateAfterwards)
{
    player.rewind();
    bool wasGenerating;

    {
        // Everything the job needs is in place before the worker can see it.
        const std::lock_guard<std::mutex> g (stateLock);
        wasGenerating = state.generateRequested;
        sourceFile = file;
        requestedSelection = selection;
        state.generateRequested = generateAfterwards;
        ++pendingLoads;
    }

    post ([this, file, wasGenerating]
    {
        busy = Busy::loading;
        auto result = AudioFileManager::load (file);
        const std::lock_guard<std::mutex> g (stateLock);
        --pendingLoads;

        if (file != sourceFile)
            return;   // a newer load is queued

        if (result.clip == nullptr)
        {
            // Keep whatever was loaded before; report the problem.
            state.message = result.error;
            state.messageIsError = true;

            if (state.clip != nullptr)
            {
                sourceFile = state.clip->file;
                state.generateRequested = wasGenerating;
            }

            return;
        }

        state.clip = result.clip;
        state.selection = requestedSelection.clampedTo (result.clip->length());
        state.analysis = nullptr;
        state.render = nullptr;
        state.message = {};
        state.messageIsError = false;
    });
}

void KeneProcessor::setSelection (Selection selection)
{
    {
        const std::lock_guard<std::mutex> g (stateLock);

        if (state.clip == nullptr)
            return;

        const auto s = selection.clampedTo (state.clip->length());

        if (s == state.selection)
            return;

        state.selection = s;
        requestedSelection = s;
        state.message = {};
    }

    player.rewind();
    notify();
}

void KeneProcessor::setUseBpm (bool shouldUse)
{
    {
        const std::lock_guard<std::mutex> g (stateLock);
        state.useBpm = shouldUse;
    }

    notify();
}

std::shared_ptr<const AnalysisResult> KeneProcessor::ensureAnalysis (std::shared_ptr<const AudioClip> clip,
                                                                     Selection selection, bool useBpm)
{
    {
        const std::lock_guard<std::mutex> g (stateLock);

        if (state.analysis != nullptr && state.clip == clip && state.analysis->range == selection
            && (state.analysis->bpmRequested || ! useBpm))
            return state.analysis;
    }

    busy = Busy::analyzing;
    auto result = std::make_shared<AnalysisResult> (
        AudioAnalyzer::analyze (clip->audio, clip->sampleRate, selection, useBpm));

    const std::lock_guard<std::mutex> g (stateLock);

    if (state.clip == clip)
        state.analysis = result;

    return result;
}

void KeneProcessor::analyze()
{
    post ([this]
    {
        std::shared_ptr<const AudioClip> clip;
        Selection selection;
        bool useBpm;

        {
            const std::lock_guard<std::mutex> g (stateLock);
            clip = state.clip;
            selection = state.selection;
            useBpm = state.useBpm;
            state.analysis = nullptr;   // an explicit Analyze always runs again
        }

        if (clip != nullptr)
            ensureAnalysis (clip, selection, useBpm);
        else
            setMessage ("Load an audio file first.", true);
    });
}

void KeneProcessor::generate()
{
    {
        const std::lock_guard<std::mutex> g (stateLock);

        if (state.clip == nullptr && sourceFile == juce::File())
        {
            state.message = "Load an audio file first.";
            state.messageIsError = true;
            return;
        }

        state.generateRequested = true;
        state.message = {};
        state.messageIsError = false;
    }

    notify();
}

void KeneProcessor::regenerate()
{
    {
        const std::lock_guard<std::mutex> g (stateLock);
        seed = (juce::uint64) juce::Random::getSystemRandom().nextInt64() | 1u;
    }

    generate();
}

void KeneProcessor::playOriginal()
{
    player.play (false);
}

void KeneProcessor::preview()
{
    bool needsRender;

    {
        const std::lock_guard<std::mutex> g (stateLock);
        needsRender = ! state.generateRequested;
    }

    if (needsRender)
        generate();

    player.play (true);
}

/** Worker thread. Returns an up-to-date render for the current settings. */
std::shared_ptr<const RenderResult> KeneProcessor::ensureRender()
{
    std::shared_ptr<const AudioClip> clip;
    std::shared_ptr<const RenderResult> existing;
    Selection selection;
    juce::uint64 currentSeed;
    bool useBpm;

    {
        const std::lock_guard<std::mutex> g (stateLock);
        clip = state.clip;
        selection = state.selection;
        existing = state.render;
        currentSeed = seed;
        useBpm = state.useBpm;
    }

    if (clip == nullptr)
        return nullptr;

    const auto analysis = ensureAnalysis (clip, selection, useBpm);
    const auto settings = currentSettings (useBpm ? analysis->bpm : 0.0);

    if (existing != nullptr && existing->clip == clip && existing->selection == selection
        && existing->seed == currentSeed && existing->settings == settings)
        return existing;

    busy = Busy::rendering;
    auto result = std::make_shared<RenderResult>();
    result->clip = clip;
    result->selection = selection;
    result->seed = currentSeed;
    result->settings = settings;
    result->wet = ScratchEngine::render (clip->audio, clip->sampleRate, selection, settings, analysis.get(), currentSeed);

    const std::lock_guard<std::mutex> g (stateLock);

    if (state.clip == clip && state.selection == selection)
        state.render = result;

    return result;
}

/** Worker thread. */
void KeneProcessor::synchronise()
{
    bool wantRender;

    {
        const std::lock_guard<std::mutex> g (stateLock);
        wantRender = state.generateRequested && state.clip != nullptr;
    }

    if (wantRender)
        ensureRender();

    std::shared_ptr<const AudioClip> clip;
    std::shared_ptr<const RenderResult> render;
    Selection selection;

    {
        const std::lock_guard<std::mutex> g (stateLock);
        clip = state.clip;
        selection = state.selection;
        render = state.render;
    }

    // A render for another file or selection must never be heard.
    if (render != nullptr && (render->clip != clip || render->selection != selection))
        render = nullptr;

    const double rate = hostSampleRate.load();

    if (clip == publishedClip && selection == publishedSelection && render == publishedRender && rate == publishedRate)
        return;

    if (clip != nullptr)
    {
        if (clip != publishedClip || selection != publishedSelection || contentCounter == 0)
            ++contentCounter;

        auto data = std::make_shared<PlaybackData>();
        data->sampleRate = rate;
        data->contentId = contentCounter;

        juce::AudioBuffer<float> dry (clip->audio.getNumChannels(), (int) selection.length());

        for (int ch = 0; ch < dry.getNumChannels(); ++ch)
            dry.copyFrom (ch, 0, clip->audio, ch, (int) selection.start, dry.getNumSamples());

        data->dry = SincInterpolator::convertRate (dry, clip->sampleRate, rate);

        if (render != nullptr)
            data->wet = SincInterpolator::convertRate (render->wet, clip->sampleRate, rate);

        player.publish (std::move (data));
    }

    publishedClip = clip;
    publishedSelection = selection;
    publishedRender = render;
    publishedRate = rate;
}

bool KeneProcessor::hasPendingWork() const
{
    std::shared_ptr<const AudioClip> clip;
    std::shared_ptr<const RenderResult> render;

    {
        const std::lock_guard<std::mutex> g (stateLock);

        if (! jobs.empty() || jobRunning.load())
            return true;

        if (state.clip == nullptr || ! state.generateRequested)
            return false;

        render = state.render;

        if (render == nullptr || render->clip != state.clip || render->selection != state.selection
            || render->seed != seed)
            return true;
    }

    auto wanted = currentSettings (render->settings.bpm);
    return wanted != render->settings;
}

void KeneProcessor::run()
{
    while (! threadShouldExit())
    {
        std::function<void()> job;

        {
            const std::lock_guard<std::mutex> g (stateLock);

            if (! jobs.empty())
            {
                job = std::move (jobs.front());
                jobs.pop_front();
                jobRunning = true;
            }
        }

        try
        {
            if (job != nullptr)
                job();
            else
                synchronise();     // also picks up parameter automation
        }
        catch (const std::exception& e)
        {
            setMessage (juce::String ("Processing failed: ") + e.what(), true);
            const std::lock_guard<std::mutex> g (stateLock);
            state.generateRequested = false;
        }

        busy = Busy::idle;

        if (job != nullptr)
        {
            jobRunning = false;
            continue;
        }

        wait (30);
    }
}

bool KeneProcessor::waitUntilIdle (int timeoutMs)
{
    const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    int quiet = 0;

    while (juce::Time::getMillisecondCounter() < deadline)
    {
        quiet = (! hasPendingWork() && busy.load() == Busy::idle) ? quiet + 1 : 0;

        if (quiet >= 20)     // ~100 ms, enough for playback data to be republished
            return true;

        juce::Thread::sleep (5);
    }

    return false;
}

//==============================================================================
void KeneProcessor::setExportOptions (const ExportOptions& options)
{
    const std::lock_guard<std::mutex> g (stateLock);
    state.exportOptions = options;
}

void KeneProcessor::exportWav (const juce::File& target)
{
    // Capture Dry/Wet now: it is what the user hears at the moment of pressing Export.
    const float dryWet = currentDryWet();
    generate();

    post ([this, target, dryWet]
    {
        const auto render = ensureRender();

        if (render == nullptr)
        {
            setMessage ("Nothing to export: load an audio file first.", true);
            return;
        }

        busy = Busy::exporting;
        ExportOptions options;

        {
            const std::lock_guard<std::mutex> g (stateLock);
            options = state.exportOptions;
        }

        if (target == render->clip->file)
        {
            setMessage ("Choose a new name: the source file is not overwritten.", true);
            return;
        }

        const auto mixed = ExportManager::mix (render->clip->audio, render->selection, render->wet, dryWet, options);
        const auto error = ExportManager::writeWav (target, mixed, render->clip->sampleRate, options.bitDepth);

        setMessage (error.isEmpty() ? "Exported " + target.getFileName() : error, error.isNotEmpty());
    });
}

//==============================================================================
void KeneProcessor::applyPreset (const Preset& preset)
{
    auto set = [this] (const char* id, float value)
    {
        if (auto* p = parameters.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    };

    set (ParamIDs::amount, preset.settings.amount * 100.0f);
    set (ParamIDs::speed, preset.settings.speed);
    set (ParamIDs::variation, preset.settings.variation * 100.0f);
    set (ParamIDs::dryWet, preset.dryWet * 100.0f);
    set (ParamIDs::mode, (float) preset.settings.mode);

    {
        const std::lock_guard<std::mutex> g (stateLock);
        state.presetName = preset.name;
    }

    notify();
}

juce::String KeneProcessor::saveUserPreset (const juce::String& name)
{
    const auto error = presets.save (name, currentSettings (0.0), currentDryWet());

    if (error.isEmpty())
    {
        const std::lock_guard<std::mutex> g (stateLock);
        state.presetName = name.trim();
    }

    return error;
}

bool KeneProcessor::deleteUserPreset (const juce::String& name)
{
    if (! presets.remove (name))
        return false;

    const std::lock_guard<std::mutex> g (stateLock);
    state.presetName = "Default";
    return true;
}

//==============================================================================
void KeneProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    auto tree = parameters.copyState();
    juce::ValueTree session ("SESSION");

    {
        const std::lock_guard<std::mutex> g (stateLock);
        const bool loaded = pendingLoads == 0 && state.clip != nullptr && state.clip->file == sourceFile;
        const auto selection = loaded ? state.selection : requestedSelection;

        session.setProperty ("version", 1, nullptr);
        session.setProperty ("file", sourceFile.getFullPathName(), nullptr);
        session.setProperty ("selStart", (juce::int64) selection.start, nullptr);
        session.setProperty ("selEnd", (juce::int64) selection.end, nullptr);
        session.setProperty ("seed", juce::String ((juce::int64) seed), nullptr);
        session.setProperty ("generated", state.generateRequested, nullptr);
        session.setProperty ("useBpm", state.useBpm, nullptr);
        session.setProperty ("preset", state.presetName, nullptr);
        session.setProperty ("bitDepth", state.exportOptions.bitDepth, nullptr);
        session.setProperty ("normalize", state.exportOptions.normalize, nullptr);
        session.setProperty ("fullFile", state.exportOptions.fullFile, nullptr);
        session.setProperty ("loop", player.isLooping(), nullptr);
        session.setProperty ("editorWidth", editorWidth.load(), nullptr);
    }

    tree.removeChild (tree.getChildWithName ("SESSION"), nullptr);
    tree.appendChild (session, nullptr);

    if (const auto xml = tree.createXml())
        copyXmlToBinary (*xml, destination);
}

void KeneProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);

    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    const auto session = tree.getChildWithName ("SESSION").createCopy();
    tree.removeChild (tree.getChildWithName ("SESSION"), nullptr);
    parameters.replaceState (tree);

    if (! session.isValid())
        return;

    const auto path = session.getProperty ("file").toString();
    const Selection selection { (juce::int64) session.getProperty ("selStart", 0),
                                (juce::int64) session.getProperty ("selEnd", 0) };
    const bool generated = session.getProperty ("generated", false);

    player.setLooping (session.getProperty ("loop", false));
    editorWidth = (int) session.getProperty ("editorWidth", 0);

    {
        const std::lock_guard<std::mutex> g (stateLock);
        seed = (juce::uint64) session.getProperty ("seed", "1").toString().getLargeIntValue();
        state.useBpm = session.getProperty ("useBpm", false);
        state.presetName = session.getProperty ("preset", "Default").toString();
        state.exportOptions.bitDepth = session.getProperty ("bitDepth", 24);
        state.exportOptions.normalize = session.getProperty ("normalize", false);
        state.exportOptions.fullFile = session.getProperty ("fullFile", false);
    }

    if (juce::File::isAbsolutePath (path))
        requestLoad (juce::File (path), selection, generated);

    notify();
}

juce::AudioProcessorEditor* KeneProcessor::createEditor()   { return new KeneEditor (*this); }

} // namespace kene

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()    { return new kene::KeneProcessor(); }
