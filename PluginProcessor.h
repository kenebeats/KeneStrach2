#pragma once

#include "AudioAnalyzer.h"
#include "AudioFileManager.h"
#include "ExportManager.h"
#include "PresetManager.h"
#include "PreviewPlayer.h"
#include "ScratchEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <deque>
#include <functional>
#include <mutex>

namespace kene
{

namespace ParamIDs
{
    constexpr const char* amount    = "amount";
    constexpr const char* speed     = "speed";
    constexpr const char* variation = "variation";
    constexpr const char* dryWet    = "drywet";
    constexpr const char* mode      = "mode";
}

enum class Busy { idle, loading, analyzing, rendering, exporting };

struct RenderResult
{
    juce::AudioBuffer<float> wet;            // file sample rate, selection length
    std::shared_ptr<const AudioClip> clip;
    Selection selection;
    ScratchSettings settings;
    juce::uint64 seed = 0;
};

/** Everything the editor needs, copied in one go. */
struct UiState
{
    std::shared_ptr<const AudioClip> clip;
    Selection selection;
    std::shared_ptr<const AnalysisResult> analysis;
    std::shared_ptr<const RenderResult> render;
    bool generateRequested = false;
    bool useBpm = false;
    juce::String message;
    bool messageIsError = false;
    juce::String presetName;
    ExportOptions exportOptions;
    Busy busy = Busy::idle;
};

class KeneProcessor : public juce::AudioProcessor,
                      private juce::Thread
{
public:
    KeneProcessor();
    ~KeneProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                 { return true; }
    const juce::String getName() const override     { return "KENE Scratch Generator"; }
    bool acceptsMidi() const override               { return false; }
    bool producesMidi() const override              { return false; }
    double getTailLengthSeconds() const override    { return 0.0; }
    int getNumPrograms() override                   { return 1; }
    int getCurrentProgram() override                { return 0; }
    void setCurrentProgram (int) override           {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Session control (message thread). Heavy work happens on the worker thread.
    void loadFile (const juce::File& file);
    void setSelection (Selection selection);
    void analyze();
    void generate();
    void regenerate();
    void setUseBpm (bool);
    void exportWav (const juce::File& target);
    void setExportOptions (const ExportOptions&);

    void playOriginal();
    void preview();
    void stopPlayback()                   { player.stop(); }

    void applyPreset (const Preset&);
    juce::String saveUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name);

    UiState getUiState() const;
    ScratchSettings currentSettings (double bpm) const;
    float currentDryWet() const;

    /** Blocks until the worker has nothing left to do (used by the tests). */
    bool waitUntilIdle (int timeoutMs);

    juce::AudioProcessorValueTreeState parameters;
    PreviewPlayer player;
    PresetManager presets;

    std::atomic<int> editorWidth { 0 };   // remembered UI size

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void run() override;
    void requestLoad (const juce::File&, Selection, bool generateAfterwards);
    void post (std::function<void()> job);
    void synchronise();                       // worker: bring analysis/render/playback up to date
    std::shared_ptr<const AnalysisResult> ensureAnalysis (std::shared_ptr<const AudioClip>, Selection, bool useBpm);
    std::shared_ptr<const RenderResult> ensureRender();
    bool hasPendingWork() const;
    void setMessage (const juce::String&, bool isError);

    std::atomic<float>* amountValue = nullptr;
    std::atomic<float>* speedValue = nullptr;
    std::atomic<float>* variationValue = nullptr;
    std::atomic<float>* dryWetValue = nullptr;
    std::atomic<float>* modeValue = nullptr;

    mutable std::mutex stateLock;             // never taken by the audio thread
    UiState state;
    juce::uint64 seed = 1;
    juce::File sourceFile;                    // kept even if loading fails, so the project keeps its path
    Selection requestedSelection;
    int pendingLoads = 0;
    std::deque<std::function<void()>> jobs;

    std::atomic<double> hostSampleRate { 44100.0 };
    std::atomic<Busy> busy { Busy::idle };
    std::atomic<bool> jobRunning { false };

    // Worker-thread-only bookkeeping of what is currently published.
    std::shared_ptr<const AudioClip> publishedClip;
    std::shared_ptr<const RenderResult> publishedRender;
    Selection publishedSelection;
    double publishedRate = 0.0;
    juce::uint64 contentCounter = 0;
    std::atomic<bool> playbackStale { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeneProcessor)
};

} // namespace kene
