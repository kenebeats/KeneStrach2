#include "WaveformDisplay.h"

#include "KeneLookAndFeel.h"

namespace kene
{
namespace
{
    constexpr float barSpacing = 6.0f;

    float peakOf (const juce::AudioBuffer<float>& audio, juce::int64 from, juce::int64 to)
    {
        from = juce::jlimit<juce::int64> (0, audio.getNumSamples(), from);
        to = juce::jlimit<juce::int64> (from, audio.getNumSamples(), to);
        float peak = 0.0f;

        if (to > from)
            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
                peak = juce::jmax (peak, audio.getMagnitude (ch, (int) from, (int) (to - from)));

        return peak;
    }
}

WaveformDisplay::WaveformDisplay()
{
    setTooltip ("Drag to select a region. Double-click selects everything. Click inside the selection to seek.");
}

float WaveformDisplay::xFor (juce::int64 sample) const
{
    const float width = (float) (getWidth() - 2 * margin);
    return (float) margin + (clip != nullptr && clip->length() > 0
                                 ? width * (float) ((double) sample / (double) clip->length()) : 0.0f);
}

juce::int64 WaveformDisplay::sampleFor (float x) const
{
    if (clip == nullptr)
        return 0;

    const double width = juce::jmax (1, getWidth() - 2 * margin);
    return (juce::int64) std::llround (juce::jlimit (0.0, 1.0, (x - margin) / width) * (double) clip->length());
}

void WaveformDisplay::setContent (const UiState& state, bool showProcessed)
{
    auto newRender = showProcessed ? state.render : nullptr;

    if (newRender != nullptr && (newRender->clip != state.clip || newRender->selection != state.selection))
        newRender = nullptr;

    const bool peaksChanged = clip != state.clip || render != newRender;
    const bool selectionChanged = drag == Drag::none && selection != state.selection;

    if (! peaksChanged && ! selectionChanged && analysis == state.analysis)
        return;

    if (clip != state.clip)
        drag = Drag::none;

    clip = state.clip;
    render = newRender;
    analysis = state.analysis;

    if (drag == Drag::none)
        selection = state.selection;

    if (peaksChanged)
        rebuildPeaks();

    repaint();
}

void WaveformDisplay::rebuildPeaks()
{
    dryPeaks.clear();
    wetPeaks.clear();

    if (clip == nullptr)
        return;

    const int bars = juce::jmax (1, (int) ((float) (getWidth() - 2 * margin) / barSpacing));
    const auto length = clip->length();

    for (int i = 0; i < bars; ++i)
    {
        const auto a = length * i / bars;
        const auto b = juce::jmax (a + 1, length * (i + 1) / bars);
        dryPeaks.push_back (peakOf (clip->audio, a, b));

        if (render != nullptr)
            wetPeaks.push_back (peakOf (render->wet, a - render->selection.start, b - render->selection.start));
    }
}

void WaveformDisplay::setPlayhead (float progress, bool visible)
{
    if (progress == playhead && visible == playheadVisible)
        return;

    playhead = progress;
    playheadVisible = visible;
    repaint();
}

void WaveformDisplay::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced ((float) margin, 0.0f);
    const float mid = area.getCentreY();

    if (clip == nullptr)
    {
        g.setColour (Colours::outline);
        g.drawRect (area, 1.0f);
        g.setColour (Colours::dimText);
        g.setFont (Fonts::regular (20.0f, 0.04f));
        g.drawText ("Drop a WAV, MP3 or AIFF file here", area, juce::Justification::centred);
        return;
    }

    const float x1 = xFor (selection.start), x2 = xFor (selection.end);

    if (analysis != nullptr)
    {
        g.setColour (juce::Colour (0xff0f0f10));

        for (const auto& s : analysis->silences)
            g.fillRect (juce::Rectangle<float> (xFor (s.start), area.getY() + 1.0f,
                                                xFor (s.end) - xFor (s.start), area.getHeight() - 2.0f));
    }

    float maximum = 0.0f;

    for (float p : dryPeaks)
        maximum = juce::jmax (maximum, p);

    // Quiet files are zoomed for visibility, but never by more than 4x.
    const float zoom = 1.0f / juce::jlimit (0.25f, 1.0f, maximum);
    const float halfMax = area.getHeight() * 0.43f;
    const float step = dryPeaks.empty() ? barSpacing : area.getWidth() / (float) dryPeaks.size();

    for (size_t i = 0; i < dryPeaks.size(); ++i)
    {
        const float x = area.getX() + ((float) i + 0.5f) * step;
        const bool inside = x >= x1 && x <= x2;
        const float peak = inside && i < wetPeaks.size() ? wetPeaks[i] : dryPeaks[i];
        const float h = juce::jmax (1.0f, juce::jmin (1.0f, peak * zoom) * halfMax);

        g.setColour (inside ? juce::Colour (0xff6e6e70) : juce::Colour (0xff3b3b3d));
        g.fillRect (juce::Rectangle<float> (x - 1.4f, mid - h, 2.8f, h * 2.0f));
    }

    if (analysis != nullptr)
    {
        g.setColour (juce::Colour (0xffa0a0a0));

        for (auto t : analysis->transients)
            g.fillRect (juce::Rectangle<float> (xFor (t) - 0.5f, area.getBottom() - 9.0f, 1.2f, 8.0f));
    }

    g.setColour (Colours::faint);
    g.drawRect (area, 1.0f);

    for (float x : { x1, x2 })
    {
        g.setColour (juce::Colour (0xff8c8c8e));
        g.fillRect (juce::Rectangle<float> (x - 0.9f, area.getY(), 1.8f, area.getHeight()));

        juce::Path top, bottom;
        top.addTriangle (x - 6.0f, area.getY(), x + 6.0f, area.getY(), x, area.getY() + 11.0f);
        bottom.addTriangle (x - 6.0f, area.getBottom(), x + 6.0f, area.getBottom(), x, area.getBottom() - 11.0f);
        g.fillPath (top);
        g.fillPath (bottom);
    }

    if (playheadVisible)
    {
        const float x = x1 + (x2 - x1) * playhead;
        g.setColour (Colours::white);
        g.fillRect (juce::Rectangle<float> (x - 0.75f, area.getY() + 1.0f, 1.5f, area.getHeight() - 2.0f));
    }
}

void WaveformDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (clip == nullptr)
    {
        if (onEmptyClick != nullptr)
            onEmptyClick();
        return;
    }

    beforeDrag = selection;
    const float toStart = std::abs ((float) e.x - xFor (selection.start));
    const float toEnd = std::abs ((float) e.x - xFor (selection.end));

    if (juce::jmin (toStart, toEnd) <= 9.0f)
        drag = toStart < toEnd ? Drag::start : Drag::end;
    else
        drag = Drag::create;

    anchor = sampleFor ((float) e.x);
}

void WaveformDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (clip == nullptr || drag == Drag::none)
        return;

    if (drag == Drag::create && std::abs (e.getDistanceFromDragStartX()) < 4)
        return;

    const auto minimum = juce::jmin (clip->length(), (juce::int64) (clip->sampleRate * 0.05));
    const auto s = sampleFor ((float) e.x);

    if (drag == Drag::start)
        selection.start = juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (0, selection.end - minimum), s);
    else if (drag == Drag::end)
        selection.end = juce::jlimit<juce::int64> (juce::jmin (clip->length(), selection.start + minimum), clip->length(), s);
    else
    {
        selection.start = juce::jmin (anchor, s);
        selection.end = juce::jmin (clip->length(), juce::jmax (anchor, s, selection.start + minimum));
        selection.start = juce::jmax<juce::int64> (0, juce::jmin (selection.start, selection.end - minimum));
    }

    repaint();
}

void WaveformDisplay::mouseUp (const juce::MouseEvent& e)
{
    const auto mode = std::exchange (drag, Drag::none);

    if (clip == nullptr || mode == Drag::none || e.getNumberOfClicks() > 1)
        return;

    if (selection != beforeDrag)
    {
        if (onSelectionChanged != nullptr)
            onSelectionChanged (selection);
    }
    else if (mode == Drag::create && std::abs (e.getDistanceFromDragStartX()) < 4)
    {
        const auto s = sampleFor ((float) e.x);

        if (s >= selection.start && s < selection.end && onSeek != nullptr)
            onSeek ((float) ((double) (s - selection.start) / (double) selection.length()));
    }
}

void WaveformDisplay::mouseMove (const juce::MouseEvent& e)
{
    const bool nearHandle = clip != nullptr
                            && (std::abs ((float) e.x - xFor (selection.start)) <= 9.0f
                                || std::abs ((float) e.x - xFor (selection.end)) <= 9.0f);

    setMouseCursor (nearHandle ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void WaveformDisplay::mouseDoubleClick (const juce::MouseEvent&)
{
    if (clip == nullptr)
        return;

    drag = Drag::none;
    selection = { 0, clip->length() };

    if (onSelectionChanged != nullptr)
        onSelectionChanged (selection);

    repaint();
}

} // namespace kene
