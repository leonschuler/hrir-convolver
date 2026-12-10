#pragma once

#include "PluginProcessor.h"

// The big picture in the middle of the window: our room as a 3D wireframe.
//   Room view   (t = 0): seen at an angle, slowly turning; drag to turn it yourself.
//   Source view (t = 1): seen straight from above; drag the source dot to move it.
// Switching animates the camera between the two (0.7 s).
//
// No 3D library: every point in the room is turned into a screen point by project()
// (rotate around the vertical axis, tilt, add a little perspective). Then JUCE draws lines.
class RoomView final : public juce::Component,
                       private juce::Timer
{
public:
    explicit RoomView (HRIRConvolverProcessor&);

    void setTopView (bool top);                  // starts the camera animation
    bool isTopView() const                       { return targetT > 0.5f; }

    // ===== Called by JUCE (override) ======================================
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    void timerCallback() override;               // 60x per second: animation + spin

    // A room point on the screen: where, how far away (depth), how many pixels per metre there.
    struct Projected { juce::Point<float> point; float depth, pixelsPerMetre; };

    // Everything project() needs, worked out once per frame.
    struct Camera
    {
        float cosYaw, sinYaw, cosPitch, sinPitch;    // the two rotations
        float scale;                                 // pixels per metre (without perspective)
        float viewDistance, perspective;             // perspective: 1 = full, 0 = none (top view)
        juce::Point<float> centre;
        float yMiddle;                               // the height that sits at the centre

        Projected project (float x, float y, float z) const;   // x right, y up, z front (metres)
    };
    Camera makeCamera() const;
    float topScale() const;                      // pixels per metre in the top view
    float roomScale() const;                     // pixels per metre in the 3D view
    float earHeight() const;
    void moveSourceTo (juce::Point<float> screenPoint);

    HRIRConvolverProcessor& processor;

    // To change parameters from the mouse, as one "gesture" (Logic records it as automation).
    juce::ParameterAttachment azimuthAttachment, distanceAttachment, xAttachment, yAttachment;

    float t = 0.0f, targetT = 0.0f, animationFrom = 0.0f;   // camera: 0 = room view, 1 = top view
    double animationStart = 0.0, lastTick = 0.0;
    bool animating = false;
    float spinDegrees = -32.0f, pitchDegrees = 24.0f;

    enum class Drag { none, orbit, source };
    Drag drag = Drag::none;
    float spinAtDragStart = 0.0f, pitchAtDragStart = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomView)
};
