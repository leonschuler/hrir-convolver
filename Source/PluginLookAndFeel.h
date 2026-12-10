#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// The plugin's colours in one place (dark like Logic, one accent: teal = the source).
namespace Theme
{
    inline const juce::Colour window     { 0xff17181b };
    inline const juce::Colour stage      { 0xff141517 };   // background of the room view
    inline const juce::Colour stageGlow  { 0xff2a2b30 };
    inline const juce::Colour control    { 0xff1e1f23 };   // buttons, knob bodies
    inline const juce::Colour track      { 0xff2e3036 };   // empty knob arc, meter background
    inline const juce::Colour selected   { 0xff3a3c43 };   // selected tab
    inline const juce::Colour hairline   = juce::Colours::white.withAlpha (0.08f);
    inline const juce::Colour text       { 0xffececee };
    inline const juce::Colour textDim    { 0xff9a9ba2 };
    inline const juce::Colour head       { 0xffc9cad0 };
    inline const juce::Colour accent     { 0xff5ed3b4 };   // the source
    inline const juce::Colour accentText { 0xff8fe6ce };
}

// LookAndFeel = how JUCE draws its standard components. We override only what we use:
// knobs (rotary sliders), on/off switches (toggle buttons) and text buttons.
// Like a "skin": the components keep their behaviour, only the drawing changes.
class PluginLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PluginLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPosProportional,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool highlighted, bool down) override;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    // Buttons with this property set draw as a segment of a tab bar (no border).
    static constexpr const char* tabProperty = "isTab";
};
