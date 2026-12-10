#pragma once

#include "PluginProcessor.h"

// The two ways to place the source in the "Source" panel.

// Angle mode: a round dial with the listener's head in the middle. Drag the dot around
// the head; it follows the mouse. Arrow keys: 5 degrees. Double-click: front.
class DirectionDial final : public juce::Component
{
public:
    explicit DirectionDial (HRIRConvolverProcessor&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void setFromMouse (juce::Point<float> position);

    HRIRConvolverProcessor& processor;
    juce::ParameterAttachment azimuthAttachment;    // repaints when the direction changes
};

// X / Y mode: the room in miniature, seen from above. Click or drag anywhere to put the
// source there. Arrow keys: 10 cm.
class XYPad final : public juce::Component
{
public:
    explicit XYPad (HRIRConvolverProcessor&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    float pixelsPerMetre() const;
    void setPosition (float x, float y);              // metres, kept inside the room

    HRIRConvolverProcessor& processor;
    juce::ParameterAttachment xAttachment, yAttachment;
};
