#include "KeneLookAndFeel.h"

#include "BinaryData.h"

namespace kene
{
namespace
{
    juce::Font make (juce::Typeface::Ptr face, float height, float tracking)
    {
        return juce::Font (juce::FontOptions (face).withHeight (height).withKerningFactor (tracking));
    }
}

Typefaces::Typefaces()
    : regular (juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_otf,
                                                        (size_t) BinaryData::InterRegular_otfSize)),
      medium (juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_otf,
                                                       (size_t) BinaryData::InterMedium_otfSize))
{
}

juce::Font Fonts::regular (float height, float tracking)   { return make (juce::SharedResourcePointer<Typefaces>()->regular, height, tracking); }
juce::Font Fonts::medium (float height, float tracking)    { return make (juce::SharedResourcePointer<Typefaces>()->medium, height, tracking); }

KeneLookAndFeel::KeneLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0d0d0e));
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::headerTextColourId, Colours::dimText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff242425));
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::white);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff050505));
    setColour (juce::TextEditor::textColourId, Colours::white);
    setColour (juce::TextEditor::outlineColourId, Colours::outline);
    setColour (juce::TextEditor::focusedOutlineColourId, Colours::dimText);
    setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff444446));
    setColour (juce::CaretComponent::caretColourId, Colours::white);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff111112));
    setColour (juce::TooltipWindow::textColourId, Colours::text);
    setColour (juce::TooltipWindow::outlineColourId, Colours::outline);
    setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xff9c9b9b));
    setColour (juce::ResizableWindow::backgroundColourId, Colours::background);
}

juce::Font KeneLookAndFeel::getPopupMenuFont()   { return Fonts::regular (17.0f); }

juce::Typeface::Ptr KeneLookAndFeel::getTypefaceForFont (const juce::Font& font)
{
    if (font.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return font.isBold() ? faces->medium : faces->regular;

    return LookAndFeel_V4::getTypefaceForFont (font);
}

void KeneLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float proportion,
                                        float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centre = bounds.getCentre();
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 3.0f;
    const float angle = startAngle + proportion * (endAngle - startAngle);
    const juce::PathStrokeType stroke (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colour (0xff262627));
    g.strokePath (track, stroke);

    if (proportion > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour (slider.isMouseOverOrDragging() ? Colours::white : juce::Colour (0xff9c9b9b));
        g.strokePath (value, stroke);
    }

    const float cap = radius - 11.0f;
    const auto capArea = juce::Rectangle<float> (cap * 2.0f, cap * 2.0f).withCentre (centre);

    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillEllipse (capArea.translated (0.0f, 4.0f).expanded (2.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff151516), centre.x - cap * 0.5f, centre.y - cap,
                                             juce::Colour (0xff050505), centre.x + cap * 0.4f, centre.y + cap, false));
    g.fillEllipse (capArea);
    g.setColour (juce::Colour (0xff1d1d1e));
    g.drawEllipse (capArea.reduced (0.5f), 1.2f);

    const juce::Point<float> direction (std::sin (angle), -std::cos (angle));
    g.setColour (Colours::white);
    g.drawLine ({ centre + direction * (cap * 0.55f), centre + direction * (cap * 0.86f) }, 4.0f);

    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (Colours::faint);
        g.drawEllipse (capArea.reduced (5.0f), 1.0f);
    }
}

} // namespace kene
