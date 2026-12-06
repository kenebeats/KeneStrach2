// Renders the editor to PNG files and exercises its controls.
//   KeneSnapshot <output-folder>
#include "PluginEditor.h"

#include <cmath>
#include <cstdio>

using namespace kene;

static int failures = 0;

#define CHECK(condition) \
    do { if (! (condition)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition); } } while (false)

template <class T>
static T* find (juce::Component& root, const juce::String& name = {})
{
    for (auto* child : root.getChildren())
    {
        if (auto* hit = dynamic_cast<T*> (child))
            if (name.isEmpty() || hit->getName() == name)
                return hit;

        if (auto* hit = find<T> (*child, name))
            return hit;
    }

    return nullptr;
}

static void click (KeneEditor& editor, const juce::String& name)
{
    auto* b = find<juce::Button> (editor, name);
    CHECK (b != nullptr);

    if (b == nullptr)
        return;

    CHECK (b->isVisible() && b->isEnabled() && b->onClick != nullptr);

    if (b->isEnabled() && b->onClick != nullptr)
        b->onClick();
}

static void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to)
{
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    auto event = [&] (juce::Point<float> position, bool moved)
    {
        return juce::MouseEvent (source, position, juce::ModifierKeys::leftButtonModifier, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f,
                                 &c, &c, now, from, now, 1, moved);
    };

    c.mouseDown (event (from, false));
    c.mouseDrag (event (to, from != to));
    c.mouseUp (event (to, from != to));
}

/** A short synthetic phrase: kick, noise hits and a voice-like sweep. */
static juce::AudioBuffer<float> demo()
{
    const double sr = 44100, pi = 3.14159265358979323846;
    juce::AudioBuffer<float> b (2, (int) (sr * 3.42));
    juce::Random r (11);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / sr;
        const double beat = std::fmod (t, 0.5);
        const double kick = std::sin (2 * pi * (50 + 90 * std::exp (-beat * 30)) * beat) * std::exp (-beat * 12);
        const double hat = (r.nextFloat() - 0.5) * std::exp (-std::fmod (t + 0.25, 0.5) * 35);
        const double f = 180 + 60 * std::sin (2 * pi * 0.8 * t);
        const double voice = (std::sin (2 * pi * f * t) + 0.5 * std::sin (4 * pi * f * t) + 0.3 * std::sin (6 * pi * f * t))
                             * (0.55 + 0.45 * std::sin (2 * pi * 1.3 * t));
        const float v = (float) (0.45 * kick + 0.3 * hat + 0.16 * voice);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }

    return b;
}

static void save (juce::Component& c, const juce::File& file, float scale)
{
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat().writeImageToStream (image, stream);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::getCurrentWorkingDirectory()
                            .getChildFile (juce::String::fromUTF8 (argc > 1 ? argv[1] : "snapshots"));
    folder.createDirectory();

    const auto source = folder.getChildFile ("KENE Scratch.wav");
    CHECK (ExportManager::writeWav (source, demo(), 44100, 24).isEmpty());

    KeneProcessor processor;
    processor.prepareToPlay (44100, 512);

    std::unique_ptr<juce::AudioProcessorEditor> base (processor.createEditor());
    auto& editor = dynamic_cast<KeneEditor&> (*base);
    CHECK (editor.getWidth() == KeneEditor::defaultWidth);
    editor.setSize (KeneEditor::designWidth, KeneEditor::designHeight);
    save (editor, folder.getChildFile ("ui_empty.png"), 1.0f);
    CHECK (! find<juce::Button> (editor, "GENERATE")->isEnabled());

    // Drag & drop
    CHECK (editor.isInterestedInFileDrag ({ source.getFullPathName() }));
    CHECK (! editor.isInterestedInFileDrag ({ "/tmp/readme.txt" }));
    editor.fileDragEnter ({ source.getFullPathName() }, 100, 100);
    editor.filesDropped ({ source.getFullPathName() }, 100, 100);
    CHECK (processor.waitUntilIdle (10000));
    editor.refresh();
    CHECK (processor.getUiState().clip != nullptr);

    // Waveform selection by dragging
    auto* waveform = find<WaveformDisplay> (editor);
    CHECK (waveform != nullptr);
    const float w = (float) waveform->getWidth();
    drag (*waveform, { w * 0.19f, 60.0f }, { w - 2.0f, 60.0f });
    CHECK (processor.waitUntilIdle (10000));
    editor.refresh();
    auto state = processor.getUiState();
    CHECK (state.selection.start > 0 && state.selection.end == state.clip->length());

    click (editor, "ANALYZE");
    CHECK (processor.waitUntilIdle (10000));
    editor.refresh();
    CHECK (processor.getUiState().analysis != nullptr);

    click (editor, "BPM");
    CHECK (processor.getUiState().useBpm);
    click (editor, "BPM");
    CHECK (! processor.getUiState().useBpm);

    for (const auto& name : scratchModeNames())
    {
        click (editor, name);
        CHECK (scratchModeNames()[(int) processor.currentSettings (0).mode] == name);
    }

    click (editor, "DJ Scratch");

    click (editor, "GENERATE");
    CHECK (processor.waitUntilIdle (10000));
    editor.refresh();
    state = processor.getUiState();
    CHECK (state.render != nullptr);
    CHECK (find<juce::Button> (editor, "GENERATE")->getButtonText() == "REGENERATE");
    const auto first = state.render;
    click (editor, "GENERATE");
    CHECK (processor.waitUntilIdle (10000));
    CHECK (processor.getUiState().render != first);

    click (editor, "A");
    CHECK (! processor.player.isProcessedSelected());
    click (editor, "B");
    CHECK (processor.player.isProcessedSelected());

    click (editor, "PREVIEW");
    CHECK (processor.player.isPlaying() && processor.player.isProcessedSelected());
    click (editor, "PREVIEW");
    CHECK (! processor.player.isPlaying());
    click (editor, "Play original");
    CHECK (processor.player.isPlaying() && ! processor.player.isProcessedSelected());
    click (editor, "Play original");
    CHECK (! processor.player.isPlaying());
    click (editor, "Loop");
    CHECK (processor.player.isLooping());
    click (editor, "Loop");
    CHECK (! processor.player.isLooping());

    click (editor, "Next preset");
    CHECK (processor.getUiState().presetName == "Classic Baby");
    click (editor, "Previous preset");
    CHECK (processor.getUiState().presetName == "Default");
    click (editor, "Previous preset");
    CHECK (processor.getUiState().presetName == "Wild Card");
    click (editor, "Next preset");

    // Knobs drive parameters
    int knobs = 0;

    for (auto* child : editor.getChildren())
        for (auto* c : child->getChildren())
            if (auto* s = dynamic_cast<juce::Slider*> (c))
            {
                const double before = s->getValue();
                s->setValue (s->getMinimum(), juce::sendNotificationSync);
                CHECK (s->getValue() < before);
                s->setValue (before, juce::sendNotificationSync);
                ++knobs;
            }

    CHECK (knobs == 4);

    processor.player.setProcessed (true);
    processor.player.seek (0.0f);
    CHECK (processor.waitUntilIdle (10000));
    editor.refresh();
    save (editor, folder.getChildFile ("ui_loaded.png"), 1.0f);

    click (editor, "Help");
    save (editor, folder.getChildFile ("ui_help.png"), 0.6f);
    click (editor, "CLOSE");
    click (editor, "Analysis report");
    save (editor, folder.getChildFile ("ui_report.png"), 0.6f);
    click (editor, "CLOSE");

    editor.setSize (836, 439);
    editor.refresh();
    save (editor, folder.getChildFile ("ui_small.png"), 1.0f);
    CHECK (processor.editorWidth.load() == 836);

    base.reset();
    std::printf ("UI checks finished, %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
