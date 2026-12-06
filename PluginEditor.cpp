#include "PluginEditor.h"

namespace kene
{
namespace
{
    constexpr int toolbarOffset = 63;   // y of the plugin frame inside the reference image

    juce::Rectangle<int> ref (int x, int y, int w, int h)    { return { x, y - toolbarOffset, w, h }; }
    juce::String utf8 (const char* text)                      { return juce::String::fromUTF8 (text); }

    enum class Icon { none, previous, next, presets, wave, gear, help, play, stop, refresh, download, loop };

    void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> r)
    {
        const auto c = r.getCentre();
        const juce::PathStrokeType line (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        juce::Path p;

        switch (icon)
        {
            case Icon::previous:
            case Icon::next:
            {
                const float d = icon == Icon::next ? 1.0f : -1.0f;
                p.startNewSubPath (c.x - 3.0f * d, c.y - 6.0f);
                p.lineTo (c.x + 3.0f * d, c.y);
                p.lineTo (c.x - 3.0f * d, c.y + 6.0f);
                g.strokePath (p, line);
                break;
            }
            case Icon::presets:
                p.addRoundedRectangle (c.x - 10.0f, c.y - 10.0f, 20.0f, 20.0f, 2.0f);
                p.addRectangle (c.x - 5.0f, c.y - 10.0f, 10.0f, 7.0f);
                p.startNewSubPath (c.x - 5.0f, c.y + 3.0f); p.lineTo (c.x + 5.0f, c.y + 3.0f);
                g.strokePath (p, juce::PathStrokeType (1.6f));
                break;
            case Icon::wave:
            {
                const float heights[] = { 3.0f, 8.0f, 17.0f, 11.0f, 5.0f, 2.0f };
                for (int i = 0; i < 6; ++i)
                    g.fillRect (c.x - 11.0f + (float) i * 4.0f, c.y - heights[i] * 0.5f, 1.8f, heights[i]);
                break;
            }
            case Icon::gear:
                p.addStar (c, 8, 8.0f, 11.0f);
                p.addEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
                p.setUsingNonZeroWinding (false);
                g.fillPath (p);
                break;
            case Icon::help:
                g.setFont (Fonts::medium (28.0f));
                g.drawText ("?", r, juce::Justification::centred);
                break;
            case Icon::play:
                p.addTriangle (c.x - 7.0f, c.y - 10.0f, c.x - 7.0f, c.y + 10.0f, c.x + 11.0f, c.y);
                g.fillPath (p);
                break;
            case Icon::stop:
                g.fillRect (juce::Rectangle<float> (16.0f, 16.0f).withCentre (c));
                break;
            case Icon::refresh:
            {
                const float pi = juce::MathConstants<float>::pi;
                p.addCentredArc (c.x, c.y, 11.0f, 11.0f, 0.0f, 0.30f * pi, 0.90f * pi + 0.4f, true);
                p.addCentredArc (c.x, c.y, 11.0f, 11.0f, 0.0f, 1.30f * pi, 1.90f * pi + 0.4f, true);
                g.strokePath (p, juce::PathStrokeType (2.4f));
                juce::Path heads;
                heads.addTriangle (c.x - 15.0f, c.y + 1.0f, c.x - 7.0f, c.y + 1.0f, c.x - 11.0f, c.y - 6.0f);
                heads.addTriangle (c.x + 15.0f, c.y - 1.0f, c.x + 7.0f, c.y - 1.0f, c.x + 11.0f, c.y + 6.0f);
                g.fillPath (heads);
                break;
            }
            case Icon::download:
                p.startNewSubPath (c.x, c.y - 12.0f); p.lineTo (c.x, c.y + 4.0f);
                p.startNewSubPath (c.x - 7.0f, c.y - 3.0f); p.lineTo (c.x, c.y + 4.0f); p.lineTo (c.x + 7.0f, c.y - 3.0f);
                p.startNewSubPath (c.x - 12.0f, c.y + 5.0f); p.lineTo (c.x - 12.0f, c.y + 11.0f);
                p.lineTo (c.x + 12.0f, c.y + 11.0f); p.lineTo (c.x + 12.0f, c.y + 5.0f);
                g.strokePath (p, juce::PathStrokeType (2.4f));
                break;
            case Icon::loop:
                p.addRoundedRectangle (c.x - 11.0f, c.y - 6.0f, 22.0f, 12.0f, 6.0f);
                g.strokePath (p, juce::PathStrokeType (1.8f));
                p.clear();
                p.addTriangle (c.x - 2.0f, c.y - 10.0f, c.x - 2.0f, c.y - 2.0f, c.x + 5.0f, c.y - 6.0f);
                g.fillPath (p);
                break;
            case Icon::none:
                break;
        }
    }

    /** One button class for every look in the header, transport and footer. */
    class KeneButton : public juce::Button
    {
    public:
        enum class Style { flat, boxed, round, pill };

        KeneButton (const juce::String& name, Style s, Icon i = Icon::none)
            : juce::Button (name), style (s), icon (i)
        {
            setButtonText (name);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void setIcon (Icon i)          { if (icon != i) { icon = i; repaint(); } }
        void setIconAfterText()        { iconAfterText = true; }
        void setShowText (bool b)      { showText = b; }
        void setFontHeight (float h)   { fontHeight = h; }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat();
            const bool on = getToggleState();
            const auto foreground = ! isEnabled() ? Colours::faint
                                    : (over || on) ? Colours::white : Colours::text;

            if (style == Style::boxed || style == Style::pill)
            {
                const float corner = style == Style::pill ? 5.0f : 9.0f;
                g.setColour (down ? juce::Colour (0xff161617) : on && style == Style::pill ? juce::Colour (0xff1c1c1d)
                                                                                           : Colours::raised);
                g.fillRoundedRectangle (r.reduced (1.0f), corner);
                g.setColour (over || (on && style == Style::pill) ? Colours::faint : Colours::outlineSoft);
                g.drawRoundedRectangle (r.reduced (1.0f), corner, 1.2f);
            }
            else if (style == Style::round)
            {
                g.setColour (down ? juce::Colour (0xff161617) : Colours::raised);
                g.fillEllipse (r.reduced (1.5f));
                g.setColour (over ? Colours::text : juce::Colour (0xff5a5a5c));
                g.drawEllipse (r.reduced (1.5f), 1.8f);
            }

            if (hasKeyboardFocus (false))
            {
                g.setColour (Colours::dimText);
                g.drawRoundedRectangle (r.reduced (3.0f), 7.0f, 1.0f);
            }

            const auto font = Fonts::regular (fontHeight, style == Style::flat ? 0.02f : 0.06f);
            g.setColour (foreground);
            g.setFont (font);

            if (icon == Icon::none)
            {
                g.drawText (getButtonText(), r, juce::Justification::centred, false);
                return;
            }

            if (! showText)
            {
                drawIcon (g, icon, r);
                return;
            }

            const float textWidth = juce::GlyphArrangement::getStringWidth (font, getButtonText());
            constexpr float iconWidth = 30.0f, gap = 18.0f;
            const float total = textWidth + iconWidth + gap;
            auto content = r.withSizeKeepingCentre (total, r.getHeight());
            const auto iconArea = iconAfterText ? content.removeFromRight (iconWidth) : content.removeFromLeft (iconWidth);
            content = iconAfterText ? content.withTrimmedRight (gap) : content.withTrimmedLeft (gap);

            drawIcon (g, icon, iconArea);
            g.setColour (foreground);
            g.setFont (font);
            g.drawText (getButtonText(), content.expanded (4.0f, 0.0f), juce::Justification::centred, false);
        }

    private:
        Style style;
        Icon icon;
        bool iconAfterText = false, showText = true;
        float fontHeight = 22.0f;
    };

    class ModeButton : public juce::Button
    {
    public:
        explicit ModeButton (const juce::String& name) : juce::Button (name)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            const float cy = (float) getHeight() * 0.5f;
            const auto circle = juce::Rectangle<float> (21.0f, 21.0f).withCentre ({ 13.0f, cy });
            g.setColour (getToggleState() ? Colours::text : juce::Colour (0xff2c2c2e));
            g.drawEllipse (circle, 1.4f);

            if (getToggleState())
                g.fillEllipse (circle.reduced (4.0f));

            g.setColour (getToggleState() || over ? Colours::white : Colours::dimText);
            g.setFont (Fonts::regular (21.0f, 0.02f));
            g.drawText (getName(), juce::Rectangle<int> (49, 0, getWidth() - 49, getHeight()),
                        juce::Justification::centredLeft, false);
        }
    };

    class LoadBox : public juce::Button
    {
    public:
        LoadBox() : juce::Button ("Load Audio")
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void setDragActive (bool b)    { if (dragActive != b) { dragActive = b; repaint(); } }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);

            if (dragActive || down)
            {
                g.setColour (juce::Colour (0xff121213));
                g.fillRoundedRectangle (r, 8.0f);
            }

            g.setColour (dragActive ? Colours::white : over ? Colours::faint : Colours::outlineSoft);
            g.drawRoundedRectangle (r, 8.0f, dragActive ? 2.0f : 1.2f);

            const float cx = r.getCentreX();
            juce::Path doc;
            doc.startNewSubPath (cx - 15.0f, 51.0f);
            doc.lineTo (cx + 6.0f, 51.0f);
            doc.lineTo (cx + 15.0f, 61.0f);
            doc.lineTo (cx + 15.0f, 89.0f);
            doc.lineTo (cx - 15.0f, 89.0f);
            doc.closeSubPath();
            doc.startNewSubPath (cx + 6.0f, 51.0f); doc.lineTo (cx + 6.0f, 61.0f); doc.lineTo (cx + 15.0f, 61.0f);
            doc.startNewSubPath (cx - 7.0f, 70.0f); doc.lineTo (cx + 7.0f, 70.0f);
            doc.startNewSubPath (cx - 7.0f, 78.0f); doc.lineTo (cx + 7.0f, 78.0f);
            g.setColour (over || dragActive ? Colours::white : Colours::text);
            g.strokePath (doc, juce::PathStrokeType (1.8f));

            g.setFont (Fonts::regular (23.0f, 0.04f));
            g.drawText ("LOAD AUDIO", 0, 106, getWidth(), 28, juce::Justification::centred);
            g.setColour (Colours::dimText);
            g.setFont (Fonts::regular (19.0f, 0.02f));
            g.drawText ("Drag & Drop", 0, 146, getWidth(), 22, juce::Justification::centred);
            g.drawText ("or Browse", 0, 166, getWidth(), 22, juce::Justification::centred);
        }

    private:
        bool dragActive = false;
    };

    class SeekBar : public juce::Component
    {
    public:
        std::function<void (float)> onSeek;

        void setProgress (float p)     { if (p != progress) { progress = p; repaint(); } }

        void paint (juce::Graphics& g) override
        {
            const auto track = getLocalBounds().toFloat().reduced (6.0f, 0.0f).withSizeKeepingCentre ((float) getWidth() - 12.0f, 3.0f);
            g.setColour (juce::Colour (0xff1e1e1f));
            g.fillRoundedRectangle (track, 1.5f);
            g.setColour (juce::Colour (0xff909092));
            g.fillRoundedRectangle (track.withWidth (track.getWidth() * progress), 1.5f);

            if (progress > 0.0f || isMouseOverOrDragging())
                g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f)
                                   .withCentre ({ track.getX() + track.getWidth() * progress, track.getCentreY() }));
        }

        void mouseDown (const juce::MouseEvent& e) override    { seek (e); }
        void mouseDrag (const juce::MouseEvent& e) override    { seek (e); }
        void mouseEnter (const juce::MouseEvent&) override     { repaint(); }
        void mouseExit (const juce::MouseEvent&) override      { repaint(); }

    private:
        void seek (const juce::MouseEvent& e)
        {
            if (onSeek != nullptr)
                onSeek (juce::jlimit (0.0f, 1.0f, ((float) e.x - 6.0f) / (float) juce::jmax (1, getWidth() - 12)));
        }

        float progress = 0.0f;
    };

    /** In-window dialog: avoids native modal windows, which misbehave in some hosts. */
    class Overlay : public juce::Component
    {
    public:
        Overlay()
        {
            addChildComponent (input);
            addAndMakeVisible (ok);
            addChildComponent (cancel);
            input.setFont (Fonts::regular (22.0f));
            input.setInputRestrictions (60);
            input.onReturnKey = [this] { accept(); };
            input.onEscapeKey = [this] { setVisible (false); };
            ok.onClick = [this] { accept(); };
            cancel.onClick = [this] { setVisible (false); };
            setWantsKeyboardFocus (true);
        }

        void showMessage (const juce::String& heading, const juce::String& text)
        {
            title = heading;
            body = text;
            callback = nullptr;
            input.setVisible (false);
            cancel.setVisible (false);
            ok.setButtonText ("CLOSE");
            open();
        }

        void ask (const juce::String& heading, const juce::String& text, const juce::String& initial,
                  std::function<void (const juce::String&)> onAccept)
        {
            title = heading;
            body = text;
            callback = std::move (onAccept);
            input.setText (initial, false);
            input.setVisible (true);
            cancel.setVisible (true);
            ok.setButtonText ("SAVE");
            open();
            input.grabKeyboardFocus();
            input.selectAll();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colours::black.withAlpha (0.78f));
            const auto b = box().toFloat();
            g.setColour (juce::Colour (0xff0b0b0c));
            g.fillRoundedRectangle (b, 12.0f);
            g.setColour (Colours::outline);
            g.drawRoundedRectangle (b, 12.0f, 1.4f);

            auto text = box().reduced (36, 28);
            g.setColour (Colours::white);
            g.setFont (Fonts::medium (24.0f, 0.08f));
            g.drawText (title, text.removeFromTop (34), juce::Justification::centredLeft);
            text.removeFromTop (14);
            g.setColour (Colours::text);
            g.setFont (Fonts::regular (20.0f));
            g.drawFittedText (body, text.withTrimmedBottom (70), juce::Justification::topLeft, 20, 1.0f);
        }

        void resized() override
        {
            auto b = box().reduced (36, 28);
            auto row = b.removeFromBottom (46);
            ok.setBounds (row.removeFromRight (150));
            row.removeFromRight (14);
            cancel.setBounds (row.removeFromRight (150));
            input.setBounds (box().reduced (36, 28).withTrimmedTop (96).removeFromTop (40));
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! box().contains (e.getPosition()))
                setVisible (false);
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey)
            {
                setVisible (false);
                return true;
            }

            return false;
        }

    private:
        juce::Rectangle<int> box() const
        {
            return getLocalBounds().withSizeKeepingCentre (860, input.isVisible() ? 270 : 600);
        }

        void open()
        {
            setVisible (true);
            toFront (true);
            resized();
            repaint();
        }

        void accept()
        {
            auto action = std::move (callback);
            const auto text = input.getText();
            callback = nullptr;
            setVisible (false);

            if (action != nullptr)
                action (text);
        }

        juce::String title, body;
        std::function<void (const juce::String&)> callback;
        juce::TextEditor input;
        KeneButton ok { "CLOSE", KeneButton::Style::boxed }, cancel { "CANCEL", KeneButton::Style::boxed };
    };

    /** The brand wordmark: heavy slanted capitals in brushed silver. */
    void drawLogo (juce::Graphics& g, juce::Point<float> origin)
    {
        juce::Path p;
        auto poly = [&p] (float dx, std::initializer_list<juce::Point<float>> points)
        {
            bool first = true;

            for (auto pt : points)
            {
                if (first) p.startNewSubPath (pt.x + dx, pt.y);
                else       p.lineTo (pt.x + dx, pt.y);
                first = false;
            }

            p.closeSubPath();
        };

        auto letterE = [&] (float x)
        {
            poly (x, { { 0, 0 }, { 30, 0 }, { 30, 8 }, { 10, 8 }, { 10, 15 }, { 27, 15 }, { 27, 23 },
                       { 10, 23 }, { 10, 30 }, { 30, 30 }, { 30, 38 }, { 0, 38 } });
        };

        // K
        poly (0, { { 0, 0 }, { 10, 0 }, { 10, 14 }, { 23, 0 }, { 36, 0 }, { 19, 17 }, { 34, 38 },
                   { 22, 38 }, { 12, 24 }, { 10, 26 }, { 10, 38 }, { 0, 38 } });
        letterE (37);
        // N
        poly (71, { { 0, 0 }, { 11, 0 }, { 24, 22 }, { 24, 0 }, { 34, 0 }, { 34, 38 }, { 23, 38 },
                    { 10, 16 }, { 10, 38 }, { 0, 38 } });
        letterE (109);

        constexpr float slant = 0.40f;
        p.applyTransform (juce::AffineTransform (1.0f, -slant, slant * 38.0f, 0.0f, 1.0f, 0.0f)
                              .translated (origin.x, origin.y));

        juce::ColourGradient silver (juce::Colour (0xffc9c9ca), origin.x, origin.y,
                                     juce::Colour (0xff9a9a9c), origin.x, origin.y + 38.0f, false);
        silver.addColour (0.45, juce::Colour (0xff8d8d8f));
        silver.addColour (0.55, juce::Colour (0xff5c5c5e));
        g.setGradientFill (silver);
        g.fillPath (p);
    }
}

//==============================================================================
class MainPanel : public juce::Component,
                  private juce::Timer
{
public:
    explicit MainPanel (KeneProcessor& p)
        : processor (p),
          modeAttachment (*p.parameters.getParameter (ParamIDs::mode),
                          [this] (float v) { showMode (juce::roundToInt (v)); })
    {
        setSize (KeneEditor::designWidth, KeneEditor::designHeight);

        auto add = [this] (juce::Button& b, const juce::String& tip, std::function<void()> action)
        {
            addAndMakeVisible (b);
            b.setTooltip (tip);
            b.onClick = std::move (action);
        };

        add (previousPreset, "Previous preset", [this] { stepPreset (-1); });
        add (nextPreset, "Next preset", [this] { stepPreset (1); });
        add (presetName, "Choose a preset", [this] { showPresetMenu (presetName); });
        add (presetsButton, "Load, save or delete presets", [this] { showPresetMenu (presetsButton); });
        add (reportButton, "Analysis report", [this] { showReport(); });
        add (settingsButton, "Settings", [this] { showSettings(); });
        add (helpButton, "Help", [this] { showHelp(); });
        add (loadBox, "Open a WAV, MP3 or AIFF file", [this] { chooseFile(); });
        add (playButton, "Play / stop the original audio", [this] { togglePlay (false); });
        add (loopButton, "Loop playback", [this]
        {
            processor.player.setLooping (! processor.player.isLooping());
            refresh();
        });
        add (analyzeButton, "Measure level, transients, silence (and BPM if enabled)", [this] { processor.analyze(); });
        add (bpmButton, "Detect BPM and lock the scratch timing to it", [this]
        {
            processor.setUseBpm (! state.useBpm);
            refresh();
        });
        add (previewButton, "Play / stop the scratched result", [this] { togglePlay (true); });
        add (aButton, "A: hear the original", [this] { processor.player.setProcessed (false); refresh(); });
        add (bButton, "B: hear the scratched version", [this] { processor.player.setProcessed (true); refresh(); });
        add (generateButton, "Create the scratch. Press again for a new variation.", [this]
        {
            if (state.generateRequested)  processor.regenerate();
            else                          processor.generate();

            processor.player.setProcessed (true);
            refresh();
        });
        add (exportButton, "Save the result as a WAV file", [this] { chooseExport(); });

        playButton.setShowText (false);
        loopButton.setShowText (false);
        for (auto* b : { &previousPreset, &nextPreset, &reportButton, &settingsButton, &helpButton })
            b->setShowText (false);

        analyzeButton.setIconAfterText();
        presetName.setFontHeight (27.0f);
        presetsButton.setFontHeight (24.0f);
        bpmButton.setFontHeight (16.0f);

        addAndMakeVisible (waveform);
        waveform.onSelectionChanged = [this] (Selection s) { processor.setSelection (s); };
        waveform.onSeek = [this] (float f) { processor.player.seek (f); };
        waveform.onEmptyClick = [this] { chooseFile(); };

        addAndMakeVisible (seekBar);
        seekBar.onSeek = [this] (float f) { processor.player.seek (f); };

        const char* ids[] = { ParamIDs::amount, ParamIDs::speed, ParamIDs::variation, ParamIDs::dryWet };
        const char* names[] = { "Scratch Amount", "Scratch Speed", "Variation", "Dry / Wet" };
        const double pi = juce::MathConstants<double>::pi;

        for (int i = 0; i < 4; ++i)
        {
            auto& k = knobs[(size_t) i];
            k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            k.setRotaryParameters ((float) (pi * 1.25), (float) (pi * 2.75), true);
            k.setTitle (names[i]);
            addAndMakeVisible (k);
            attachments[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                p.parameters, ids[i], k);

            if (auto* param = p.parameters.getParameter (ids[i]))
                k.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

            k.onValueChange = [this] { repaint (ref (28, 700, 1294, 50)); };
        }

        const auto modes = scratchModeNames();

        for (int i = 0; i < modes.size(); ++i)
        {
            auto* b = modeButtons.add (new ModeButton (modes[i]));
            addAndMakeVisible (b);
            b->onClick = [this, i] { modeAttachment.setValueAsCompleteGesture ((float) i); };
        }

        addChildComponent (overlay);
        layout();
        modeAttachment.sendInitialUpdate();
        refresh();
        startTimerHz (30);
    }

    void setDragActive (bool b)    { loadBox.setDragActive (b); }
    void load (const juce::File& file)
    {
        processor.loadFile (file);
        refresh();
    }

    void refresh()
    {
        state = processor.getUiState();
        const bool playing = processor.player.isPlaying();
        const bool processed = processor.player.isProcessedSelected();
        const bool loaded = state.clip != nullptr;

        waveform.setContent (state, processed);
        waveform.setPlayhead (processor.player.getProgress(), loaded && (playing || processor.player.getProgress() > 0.0f));
        seekBar.setProgress (loaded ? processor.player.getProgress() : 0.0f);

        playButton.setIcon (playing && ! processed ? Icon::stop : Icon::play);
        previewButton.setIcon (playing && processed ? Icon::stop : Icon::play);
        previewButton.setButtonText (playing && processed ? "STOP" : "PREVIEW");
        generateButton.setButtonText (state.generateRequested ? "REGENERATE" : "GENERATE");
        aButton.setToggleState (! processed, juce::dontSendNotification);
        bButton.setToggleState (processed, juce::dontSendNotification);
        loopButton.setToggleState (processor.player.isLooping(), juce::dontSendNotification);
        bpmButton.setToggleState (state.useBpm, juce::dontSendNotification);
        presetName.setButtonText (state.presetName);

        for (juce::Button* b : std::initializer_list<juce::Button*> { &playButton, &previewButton, &generateButton,
                                                                      &exportButton, &analyzeButton, &aButton, &bButton })
            b->setEnabled (loaded);

        const auto signature = juce::String::toHexString ((juce::pointer_sized_int) state.clip.get())
                               + juce::String::toHexString ((juce::pointer_sized_int) state.analysis.get())
                               + juce::String::toHexString ((juce::pointer_sized_int) state.render.get())
                               + juce::String (state.selection.start) + "," + juce::String (state.selection.end)
                               + state.message + juce::String ((int) state.busy);

        if (signature != lastSignature)
        {
            lastSignature = signature;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::background);
        g.addTransform (juce::AffineTransform::translation (0.0f, (float) -toolbarOffset));

        auto frame = [&g] (juce::Rectangle<float> r, float corner, juce::Colour fill, juce::Colour edge)
        {
            g.setColour (fill);
            g.fillRoundedRectangle (r, corner);
            g.setColour (edge);
            g.drawRoundedRectangle (r, corner, 1.5f);
        };

        frame ({ 1.0f, 64.0f, 1670.0f, 876.0f }, 20.0f, Colours::background, Colours::outline);
        frame ({ 20.0f, 155.0f, 1633.0f, 706.0f }, 20.0f, Colours::panel, Colours::outline);
        frame ({ 29.0f, 492.0f, 1294.0f, 274.0f }, 18.0f, Colours::panel, Colours::outlineSoft);
        frame ({ 1331.0f, 492.0f, 312.0f, 274.0f }, 18.0f, juce::Colour (0xff050505), Colours::outlineSoft);
        frame ({ 29.0f, 770.0f, 1614.0f, 87.0f }, 18.0f, Colours::panel, Colours::outlineSoft);

        auto text = [&g] (const juce::String& s, juce::Rectangle<int> r, const juce::Font& font, juce::Colour colour,
                          juce::Justification j = juce::Justification::centredLeft)
        {
            g.setColour (colour);
            g.setFont (font);
            g.drawText (s, r, j, true);
        };

        // Header
        drawLogo (g, { 80.0f, 90.0f });
        g.setColour (Colours::outline);
        g.fillRect (282, 93, 1, 32);
        g.fillRect (1521, 96, 1, 25);
        text ("SCRATCH GENERATOR", { 310, 92, 420, 34 }, Fonts::regular (28.0f, 0.028f), Colours::text);

        // File information
        const bool loaded = state.clip != nullptr;
        g.setColour (loaded ? Colours::dimText : Colours::faint);
        g.fillEllipse (299.0f, 198.0f, 10.0f, 10.0f);
        text (state.busy == Busy::loading ? "LOADING..." : loaded ? "AUDIO LOADED" : "NO AUDIO",
              { 326, 192, 400, 20 }, Fonts::regular (19.0f, 0.06f), Colours::text);
        text (loaded ? state.clip->file.getFileName() : utf8 ("\xe2\x80\x94"),
              { 310, 215, 900, 20 }, Fonts::regular (18.0f, 0.03f), Colours::dimText);

        text ("DURATION", { 1480, 192, 164, 20 }, Fonts::regular (19.0f, 0.08f), Colours::dimText,
              juce::Justification::centred);
        text (loaded ? juce::String (state.clip->durationSeconds(), 2) + " s" : utf8 ("\xe2\x80\x94"),
              { 1480, 215, 164, 24 }, Fonts::regular (23.0f, 0.02f), Colours::white, juce::Justification::centred);

        if (loaded && state.selection.length() < state.clip->length())
        {
            text ("SELECTION", { 1480, 252, 164, 20 }, Fonts::regular (16.0f, 0.08f), Colours::dimText,
                  juce::Justification::centred);
            text (juce::String ((double) state.selection.length() / state.clip->sampleRate, 2) + " s",
                  { 1480, 273, 164, 22 }, Fonts::regular (20.0f), Colours::text, juce::Justification::centred);
        }

        g.setColour (Colours::outline);
        g.fillRect (301, 415, 1, 50);

        // Analysis status
        const bool current = state.analysis != nullptr && state.analysis->range == state.selection;
        const auto status = state.busy == Busy::analyzing ? juce::String ("Analyzing...")
                            : current ? juce::String ("Analysis Complete")
                            : state.analysis != nullptr ? juce::String ("Selection changed")
                            : juce::String ("Not analyzed");

        g.setColour (current ? Colours::dimText : Colours::faint);
        g.fillEllipse (1348.0f, 431.0f, 16.0f, 16.0f);

        if (current)
        {
            juce::Path tick;
            tick.startNewSubPath (1352.0f, 439.0f);
            tick.lineTo (1355.0f, 442.0f);
            tick.lineTo (1360.0f, 436.0f);
            g.setColour (Colours::background);
            g.strokePath (tick, juce::PathStrokeType (1.8f));
        }

        text (status, { 1372, 428, 180, 22 }, Fonts::regular (18.0f, 0.02f), Colours::text);

        if (current)
        {
            const auto& a = *state.analysis;
            auto summary = juce::String (a.peakDb, 1) + " dB peak" + utf8 ("  \xc2\xb7  ")
                           + juce::String ((int) a.transients.size()) + " transients";

            if (a.bpmRequested)
                summary << utf8 ("  \xc2\xb7  ") << (a.bpm > 0 ? juce::String (a.bpm, 1) + " BPM" : juce::String ("no BPM"));

            text (summary, { 1348, 459, 294, 20 }, Fonts::regular (15.0f), Colours::dimText);
        }

        // Status line
        juce::String line = state.message;
        bool isError = state.messageIsError;

        if (state.busy == Busy::rendering)       { line = "Generating scratch..."; isError = false; }
        else if (state.busy == Busy::exporting)  { line = "Exporting..."; isError = false; }

        if (line.isNotEmpty())
            text ((isError ? "! " : "") + line, { 402, 468, 900, 21 }, Fonts::regular (16.0f),
                  isError ? Colours::white : Colours::dimText);

        // Knob captions and values
        const char* captions[] = { "SCRATCH AMOUNT", "SCRATCH SPEED", "VARIATION", "DRY / WET" };
        const int centres[] = { 230, 544, 842, 1136 };

        for (int i = 0; i < 4; ++i)
        {
            text (captions[i], { centres[i] - 130, 515, 260, 26 }, Fonts::regular (21.0f, 0.05f), Colours::text,
                  juce::Justification::centred);
            auto& k = knobs[(size_t) i];
            text (k.getTextFromValue (k.getValue()), { centres[i] - 90, 711, 180, 28 },
                  Fonts::regular (23.0f, 0.03f), Colours::white, juce::Justification::centred);
        }

        text ("SCRATCH MODE", { 1365, 516, 240, 24 }, Fonts::regular (21.0f, 0.05f), Colours::text);
        g.setColour (Colours::outline);
        g.fillRect (1365, 546, 238, 1);
        g.fillRect (1064, 791, 1, 48);

        // Footer
        g.fillRect (23, 898, 623, 1);
        g.fillRect (1025, 898, 623, 1);
        text ("KENE AUDIO", { 646, 887, 379, 24 }, Fonts::regular (22.0f, 0.82f), juce::Colour (0xff555557),
              juce::Justification::centred);
    }

private:
    void layout()
    {
        // Header (shifted right of the reference: the host already provides minimise/close).
        previousPreset.setBounds (ref (1170, 90, 36, 36));
        presetName.setBounds (ref (1206, 90, 122, 36));
        nextPreset.setBounds (ref (1328, 90, 36, 36));
        presetsButton.setBounds (ref (1380, 90, 134, 36));
        reportButton.setBounds (ref (1530, 90, 36, 36));
        settingsButton.setBounds (ref (1576, 90, 36, 36));
        helpButton.setBounds (ref (1620, 90, 36, 36));

        loadBox.setBounds (ref (54, 213, 192, 220));
        waveform.setBounds (ref (301 - WaveformDisplay::margin, 237, 1079 + 2 * WaveformDisplay::margin, 156));
        playButton.setBounds (ref (316, 410, 58, 58));
        seekBar.setBounds (ref (396, 428, 695, 22));
        loopButton.setBounds (ref (1096, 424, 32, 30));
        analyzeButton.setBounds (ref (1134, 413, 184, 54));
        bpmButton.setBounds (ref (1570, 427, 62, 25));

        const int centres[] = { 230, 544, 842, 1136 };

        for (int i = 0; i < 4; ++i)
            knobs[(size_t) i].setBounds (ref (centres[i] - 76, 558, 152, 152));

        for (int i = 0; i < modeButtons.size(); ++i)
            modeButtons[i]->setBounds (ref (1365, 555 + i * 25, 250, 25));

        previewButton.setBounds (ref (240, 787, 268, 54));
        aButton.setBounds (ref (539, 792, 55, 45));
        bButton.setBounds (ref (595, 792, 55, 45));
        generateButton.setBounds (ref (681, 788, 268, 54));
        exportButton.setBounds (ref (1168, 787, 264, 54));
        overlay.setBounds (getLocalBounds());
    }

    void showMode (int index)
    {
        for (int i = 0; i < modeButtons.size(); ++i)
            modeButtons[i]->setToggleState (i == index, juce::dontSendNotification);
    }

    void timerCallback() override    { refresh(); }

    void togglePlay (bool processed)
    {
        auto& player = processor.player;

        if (player.isPlaying() && player.isProcessedSelected() == processed)
            player.stop();
        else if (processed)
            processor.preview();
        else
            processor.playOriginal();

        refresh();
    }

    juce::PopupMenu::Options menuOptions (juce::Component& target)
    {
        return juce::PopupMenu::Options().withTargetComponent (target)
                                         .withParentComponent (getParentComponent())
                                         .withStandardItemHeight (22);
    }

    void stepPreset (int delta)
    {
        const auto& list = processor.presets.presets();
        const int count = (int) list.size();
        const int index = juce::jmax (0, processor.presets.indexOf (state.presetName));
        processor.applyPreset (list[(size_t) ((index + delta + count) % count)]);
        refresh();
    }

    void showPresetMenu (juce::Component& target)
    {
        processor.presets.refresh();
        juce::PopupMenu menu;
        menu.setLookAndFeel (&getLookAndFeel());
        bool userHeader = false;
        const auto& list = processor.presets.presets();
        menu.addSectionHeader ("Factory");

        for (int i = 0; i < (int) list.size(); ++i)
        {
            if (! list[(size_t) i].factory && ! std::exchange (userHeader, true))
                menu.addSectionHeader ("User");

            menu.addItem (i + 1, list[(size_t) i].name, true, list[(size_t) i].name == state.presetName);
        }

        const int currentIndex = processor.presets.indexOf (state.presetName);
        const bool canDelete = currentIndex >= 0 && ! list[(size_t) currentIndex].factory;
        menu.addSeparator();
        menu.addItem (1000, "Save preset...");
        menu.addItem (1001, "Delete current preset", canDelete);

        juce::Component::SafePointer<MainPanel> safe (this);
        menu.showMenuAsync (menuOptions (target), [safe] (int result)
        {
            if (safe == nullptr || result == 0)
                return;

            auto& self = *safe;

            if (result == 1000)
                self.askPresetName();
            else if (result == 1001)
                self.processor.deleteUserPreset (self.state.presetName);
            else if (result <= (int) self.processor.presets.presets().size())
                self.processor.applyPreset (self.processor.presets.presets()[(size_t) (result - 1)]);

            self.refresh();
        });
    }

    void askPresetName()
    {
        overlay.ask ("SAVE PRESET", "Name:", "My Preset", [this] (const juce::String& name)
        {
            const auto error = processor.saveUserPreset (name);

            if (error.isNotEmpty())
                overlay.showMessage ("PRESET NOT SAVED", error);

            refresh();
        });
    }

    void showSettings()
    {
        const auto options = state.exportOptions;
        juce::PopupMenu menu;
        menu.setLookAndFeel (&getLookAndFeel());
        menu.addItem (1, "Loop playback", true, processor.player.isLooping());
        menu.addItem (2, "BPM analysis and tempo-locked timing", true, state.useBpm);
        menu.addItem (3, "Select whole file", state.clip != nullptr);
        menu.addSectionHeader ("WAV export");
        menu.addItem (10, "16 bit", true, options.bitDepth == 16);
        menu.addItem (11, "24 bit", true, options.bitDepth == 24);
        menu.addItem (12, "32 bit float", true, options.bitDepth == 32);
        menu.addItem (13, "Normalize to -0.3 dBFS", true, options.normalize);
        menu.addItem (14, "Export whole file (selection processed in place)", true, options.fullFile);
        menu.addSectionHeader ("Window size");

        for (int percent : { 50, 70, 85, 100 })
            menu.addItem (100 + percent, juce::String (percent) + " %");

        juce::Component::SafePointer<MainPanel> safe (this);
        menu.showMenuAsync (menuOptions (settingsButton), [safe, options = ExportOptions (options)] (int result) mutable
        {
            if (safe == nullptr || result == 0)
                return;

            auto& self = *safe;
            auto& p = self.processor;

            if (result == 1)                       p.player.setLooping (! p.player.isLooping());
            else if (result == 2)                  p.setUseBpm (! self.state.useBpm);
            else if (result == 3 && self.state.clip != nullptr)
                p.setSelection ({ 0, self.state.clip->length() });
            else if (result >= 10 && result <= 12) { options.bitDepth = result == 10 ? 16 : result == 11 ? 24 : 32; p.setExportOptions (options); }
            else if (result == 13)                 { options.normalize = ! options.normalize; p.setExportOptions (options); }
            else if (result == 14)                 { options.fullFile = ! options.fullFile; p.setExportOptions (options); }
            else if (result > 100)
            {
                if (auto* editor = self.findParentComponentOfClass<juce::AudioProcessorEditor>())
                {
                    const int width = KeneEditor::designWidth * (result - 100) / 100;
                    editor->setSize (width, juce::roundToInt (width * (double) KeneEditor::designHeight / KeneEditor::designWidth));
                }
            }

            self.refresh();
        });
    }

    void showReport()
    {
        if (state.clip == nullptr)
        {
            overlay.showMessage ("ANALYSIS", "Load an audio file first.");
            return;
        }

        if (state.analysis == nullptr || state.analysis->range != state.selection)
        {
            processor.analyze();
            overlay.showMessage ("ANALYSIS", "Analysis started. Open this report again when it shows \"Analysis Complete\".");
            return;
        }

        const auto& a = *state.analysis;
        const double sr = state.clip->sampleRate;
        juce::String text;
        text << "File:  " << state.clip->file.getFileName() << "\n"
             << "Format:  " << juce::String (sr / 1000.0, 1) << " kHz, " << state.clip->audio.getNumChannels() << " channel(s)\n"
             << "Analyzed:  " << juce::String ((double) a.range.start / sr, 2) << " s to "
             << juce::String ((double) a.range.end / sr, 2) << " s\n\n"
             << "Peak level:  " << juce::String (a.peakDb, 1) << " dBFS\n"
             << "RMS level:  " << juce::String (a.rmsDb, 1) << " dBFS\n"
             << "Transients:  " << (int) a.transients.size() << "\n"
             << "Silence:  " << (int) a.silences.size() << " region(s), "
             << juce::String (a.silenceSeconds (sr), 2) << " s\n"
             << "Tempo:  ";

        if (! a.bpmRequested)   text << "not requested (enable BPM)";
        else if (a.bpm <= 0)    text << "not detected (needs 4 s or more of rhythmic audio)";
        else                    text << juce::String (a.bpm, 1) << " BPM, confidence "
                                     << juce::roundToInt (a.bpmConfidence * 100.0f) << " % (an estimate; it can be half or double)";

        overlay.showMessage ("ANALYSIS", text);
    }

    void showHelp()
    {
        overlay.showMessage ("KENE SCRATCH GENERATOR " JucePlugin_VersionString,
            "1.  Load or drop a WAV, MP3 or AIFF file.\n"
            "2.  Optionally drag on the waveform to select a region (double-click = whole file).\n"
            "3.  Choose a scratch mode and press GENERATE. Press again for a new variation.\n"
            "4.  PREVIEW plays the result. A = original, B = scratched.\n"
            "5.  EXPORT WAV saves exactly what B plays at the current Dry / Wet.\n\n"
            "Amount: how much of the timeline is scratched.\n"
            "Speed: how quickly the gestures follow each other.\n"
            "Variation: how much strokes and start points differ.\n"
            "Double-click a knob to reset it.\n\n"
            "Changing Amount, Speed, Variation or Mode re-renders in the background, so host\n"
            "automation of these is not sample-accurate. Dry / Wet is applied in real time.\n\n"
            "All processing runs locally on this computer.");
    }

    void chooseFile()
    {
        const auto start = state.clip != nullptr ? state.clip->file.getParentDirectory()
                                                 : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> ("Load audio", start, AudioFileManager::wildcard());

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult() != juce::File())
                                      load (fc.getResult());
                              });
    }

    void chooseExport()
    {
        if (state.clip == nullptr)
            return;

        const auto mode = scratchModeNames()[(int) processor.currentSettings (0.0).mode].upToFirstOccurrenceOf (" ", false, false);
        const auto suggestion = state.clip->file.getSiblingFile (state.clip->file.getFileNameWithoutExtension()
                                                                 + "_KENE_" + mode + ".wav")
                                    .getNonexistentSibling (false);
        chooser = std::make_unique<juce::FileChooser> ("Export WAV", suggestion, "*.wav");

        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult() != juce::File())
                                      processor.exportWav (fc.getResult().withFileExtension ("wav"));
                              });
    }

    KeneProcessor& processor;
    UiState state;
    juce::String lastSignature;

    KeneButton previousPreset { "Previous preset", KeneButton::Style::flat, Icon::previous },
               nextPreset { "Next preset", KeneButton::Style::flat, Icon::next },
               presetName { "Default", KeneButton::Style::flat },
               presetsButton { "Presets", KeneButton::Style::flat, Icon::presets },
               reportButton { "Analysis report", KeneButton::Style::flat, Icon::wave },
               settingsButton { "Settings", KeneButton::Style::flat, Icon::gear },
               helpButton { "Help", KeneButton::Style::flat, Icon::help },
               playButton { "Play original", KeneButton::Style::round, Icon::play },
               loopButton { "Loop", KeneButton::Style::flat, Icon::loop },
               analyzeButton { "ANALYZE", KeneButton::Style::boxed, Icon::wave },
               bpmButton { "BPM", KeneButton::Style::pill },
               previewButton { "PREVIEW", KeneButton::Style::boxed, Icon::play },
               aButton { "A", KeneButton::Style::pill },
               bButton { "B", KeneButton::Style::pill },
               generateButton { "GENERATE", KeneButton::Style::boxed, Icon::refresh },
               exportButton { "EXPORT WAV", KeneButton::Style::boxed, Icon::download };

    LoadBox loadBox;
    WaveformDisplay waveform;
    SeekBar seekBar;
    std::array<juce::Slider, 4> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> attachments;
    juce::OwnedArray<ModeButton> modeButtons;
    juce::ParameterAttachment modeAttachment;
    Overlay overlay;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
KeneEditor::KeneEditor (KeneProcessor& p)
    : juce::AudioProcessorEditor (p), owner (p)
{
    setLookAndFeel (&lookAndFeel);
    tooltips.setLookAndFeel (&lookAndFeel);
    panel = std::make_unique<MainPanel> (p);
    addAndMakeVisible (*panel);

    const int width = juce::jlimit (designWidth / 2, designWidth, p.editorWidth > 0 ? p.editorWidth.load() : defaultWidth);
    setResizable (true, true);

    const double aspect = (double) designWidth / designHeight;
    setResizeLimits (designWidth / 2, juce::roundToInt (designWidth / 2 / aspect), designWidth, designHeight);
    getConstrainer()->setFixedAspectRatio (aspect);
    setSize (width, juce::roundToInt (width / aspect));
}

KeneEditor::~KeneEditor()
{
    panel.reset();
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void KeneEditor::paint (juce::Graphics& g)    { g.fillAll (Colours::background); }

void KeneEditor::resized()
{
    if (panel == nullptr)
        return;

    const float scale = (float) getWidth() / (float) designWidth;
    panel->setTransform (juce::AffineTransform::scale (scale));
    owner.editorWidth = getWidth();
}

void KeneEditor::refresh()    { panel->refresh(); }

bool KeneEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (AudioFileManager::isSupported (juce::File (f)))
            return true;

    return false;
}

void KeneEditor::fileDragEnter (const juce::StringArray&, int, int)    { panel->setDragActive (true); }
void KeneEditor::fileDragExit (const juce::StringArray&)               { panel->setDragActive (false); }

void KeneEditor::filesDropped (const juce::StringArray& files, int, int)
{
    panel->setDragActive (false);

    for (const auto& f : files)
    {
        if (AudioFileManager::isSupported (juce::File (f)))
        {
            panel->load (juce::File (f));
            break;
        }
    }
}

} // namespace kene
