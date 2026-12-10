#include "PluginLookAndFeel.h"

PluginLookAndFeel::PluginLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Theme::window);
    setColour (juce::Label::textColourId, Theme::text);
    setColour (juce::TextButton::buttonColourId, Theme::control);
    setColour (juce::TextButton::buttonOnColourId, Theme::accent.withAlpha (0.12f));
    setColour (juce::TextButton::textColourOffId, Theme::text);
    setColour (juce::TextButton::textColourOnId, Theme::accentText);
    setColour (juce::Slider::rotarySliderFillColourId, Theme::head);
    setColour (juce::ToggleButton::textColourId, Theme::text);
    setColour (juce::PopupMenu::backgroundColourId, Theme::control);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Theme::selected);
}

void PluginLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                          float sliderPos, float startAngle, float endAngle, juce::Slider& slider)
{
    // A knob: grey arc = the whole range, coloured arc = the value, a round body with a pointer.
    const auto centre = juce::Rectangle<int> (x, y, width, height).toFloat().getCentre();
    const float radius = (float) std::min (width, height) / 2.0f - 4.0f;
    const float angle  = startAngle + sliderPos * (endAngle - startAngle);
    const juce::PathStrokeType arcStroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (Theme::track);
    g.strokePath (track, arcStroke);

    if (sliderPos > 0.002f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
        g.strokePath (value, arcStroke);
    }

    const float body = radius * 0.7f;
    g.setColour (Theme::control);
    g.fillEllipse (juce::Rectangle<float> (body * 2, body * 2).withCentre (centre));
    g.setColour (Theme::hairline);
    g.drawEllipse (juce::Rectangle<float> (body * 2, body * 2).withCentre (centre), 1.0f);

    // JUCE angles start at 12 o'clock and go clockwise.
    const auto pointAt = [&] (float r) { return centre.getPointOnCircumference (r, angle); };
    g.setColour (Theme::text);
    g.drawLine ({ pointAt (body * 0.35f), pointAt (body * 0.82f) }, 2.0f);
}

void PluginLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool, bool)
{
    // An iOS-style switch on the right, the text on the left.
    auto area = button.getLocalBounds().toFloat();
    const auto switchArea = area.removeFromRight (34.0f).withSizeKeepingCentre (34.0f, 20.0f);
    const bool on = button.getToggleState();

    g.setColour (on ? Theme::accent.darker (0.35f) : Theme::selected);
    g.fillRoundedRectangle (switchArea, 10.0f);
    g.setColour (Theme::text);
    g.fillEllipse (switchArea.reduced (2.0f).withWidth (16.0f).withX (switchArea.getX() + (on ? 16.0f : 2.0f)));

    g.setColour (button.findColour (juce::ToggleButton::textColourId));
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (button.getButtonText(), area, juce::Justification::centredLeft);
}

void PluginLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                              bool highlighted, bool)
{
    const auto area = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool on   = button.getToggleState();

    if (button.getProperties()[tabProperty])
    {
        // A tab: only the selected one has a background.
        if (on)
        {
            g.setColour (Theme::selected);
            g.fillRoundedRectangle (area, 7.0f);
        }
        return;
    }

    g.setColour (button.findColour (on ? juce::TextButton::buttonOnColourId : juce::TextButton::buttonColourId)
                     .brighter (highlighted ? 0.08f : 0.0f));
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (on ? Theme::accent.withAlpha (0.4f) : Theme::hairline);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);
}

juce::Font PluginLookAndFeel::getTextButtonFont (juce::TextButton& button, int)
{
    return juce::FontOptions (button.getProperties()[tabProperty] ? 13.0f : 12.5f);
}
