#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace kene
{

/** Waveform with draggable selection, playhead and analysis markers.

    Drag a handle to adjust the selection, drag elsewhere to make a new one,
    click to seek inside it, double-click to select the whole file. */
class WaveformDisplay : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    static constexpr int margin = 8;   // room for the handles at both ends

    std::function<void (Selection)> onSelectionChanged;
    std::function<void (float)> onSeek;          // 0..1 within the selection
    std::function<void()> onEmptyClick;

    WaveformDisplay();

    void setContent (const UiState& state, bool showProcessed);
    void setPlayhead (float progress, bool visible);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    enum class Drag { none, start, end, create };

    float xFor (juce::int64 sample) const;
    juce::int64 sampleFor (float x) const;
    void rebuildPeaks();

    std::shared_ptr<const AudioClip> clip;
    std::shared_ptr<const RenderResult> render;
    std::shared_ptr<const AnalysisResult> analysis;
    Selection selection;
    std::vector<float> dryPeaks, wetPeaks;

    Drag drag = Drag::none;
    juce::int64 anchor = 0;
    Selection beforeDrag;
    float playhead = 0.0f;
    bool playheadVisible = false;
};

} // namespace kene
