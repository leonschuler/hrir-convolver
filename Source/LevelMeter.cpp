#include "LevelMeter.h"

LevelMeter::LevelMeter (juce::String labelText)
    : label (std::move (labelText))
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

    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (label, area.removeFromLeft (40.0f), juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xff2c2e35));
    g.fillRoundedRectangle (area, 3.0f);

    // Show level in dB: -60 dB = empty, 0 dB = full.
    const float db       = juce::Decibels::gainToDecibels (level, -60.0f);
    const float fraction = juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f);
    g.setColour (db > -1.0f ? juce::Colours::red : juce::Colour (0xff4fc38a));
    g.fillRoundedRectangle (area.withWidth (area.getWidth() * fraction), 3.0f);
}
