#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace kene
{

namespace Colours
{
    const juce::Colour background  { 0xff060606 };
    const juce::Colour panel       { 0xff040404 };
    const juce::Colour raised      { 0xff0a0a0a };
    const juce::Colour outline     { 0xff222224 };
    const juce::Colour outlineSoft { 0xff161617 };
    const juce::Colour white       { 0xffe8e8e8 };
    const juce::Colour text        { 0xffb4b4b4 };
    const juce::Colour dimText     { 0xff787878 };
    const juce::Colour faint       { 0xff3a3a3a };
}

/** Shared by all open editors and released with the last one: no static
    typeface objects may survive until the plugin DLL is unloaded. */
struct Typefaces
{
    Typefaces();
    juce::Typeface::Ptr regular, medium;
};

namespace Fonts
{
    juce::Font regular (float height, float tracking = 0.0f);
    juce::Font medium (float height, float tracking = 0.0f);
}

class KeneLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KeneLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float proportion,
                           float startAngle, float endAngle, juce::Slider&) override;
    juce::Font getPopupMenuFont() override;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

private:
    juce::SharedResourcePointer<Typefaces> faces;
};

} // namespace kene
