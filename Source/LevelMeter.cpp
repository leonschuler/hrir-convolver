#include "LevelMeter.h"

LevelMeter::LevelMeter (juce::String labelText, juce::Colour barColour)
    : label (std::move (labelText)), colour (barColour)
{
}

void LevelMeter::setLevel (float newPeak)
{
    // Jump up instantly, fall back slowly - like a real meter.
    level = std::max (newPeak, level * 0.85f);
    repaint();   // ask JUCE to call paint() again soon
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();

    g.setColour (juce::Colour (0xff9a9ba2));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (label, area.removeFromLeft (36.0f), juce::Justification::centredLeft);

    area = area.withSizeKeepingCentre (area.getWidth(), 4.0f);     // a thin bar
    g.setColour (juce::Colour (0xff2e3036));
    g.fillRoundedRectangle (area, 2.0f);

    // Show level in dB: -60 dB = empty, 0 dB = full.
    const float db       = juce::Decibels::gainToDecibels (level, -60.0f);
    const float fraction = juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f);
    g.setColour (db > -1.0f ? juce::Colours::red : colour);
    g.fillRoundedRectangle (area.withWidth (area.getWidth() * fraction), 2.0f);
}
