#pragma once

#include "KeneLookAndFeel.h"
#include "PluginProcessor.h"
#include "WaveformDisplay.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace kene
{

class MainPanel;

class KeneEditor : public juce::AudioProcessorEditor,
                   public juce::FileDragAndDropTarget
{
public:
    // The layout is authored at the size of the reference design and scaled.
    static constexpr int designWidth = 1672;
    static constexpr int designHeight = 878;
    static constexpr int defaultWidth = 1170;

    explicit KeneEditor (KeneProcessor&);
    ~KeneEditor() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    /** Pulls the latest processor state into the widgets (also driven by a timer). */
    void refresh();

private:
    KeneProcessor& owner;
    KeneLookAndFeel lookAndFeel;
    std::unique_ptr<MainPanel> panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeneEditor)
};

} // namespace kene
