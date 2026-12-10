#include "SourceControls.h"
#include "PluginLookAndFeel.h"

namespace
{
    // The head seen from above: a circle with a small nose pointing to the front (up).
    void drawHead (juce::Graphics& g, juce::Point<float> centre, float radius)
    {
        juce::Path nose;
        nose.addTriangle (centre.x - radius * 0.4f, centre.y - radius * 0.85f,
                          centre.x, centre.y - radius * 1.6f,
                          centre.x + radius * 0.4f, centre.y - radius * 0.85f);
        g.setColour (Theme::head);
        g.fillPath (nose);
        g.fillEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (centre));
    }

    void drawSourceDot (juce::Graphics& g, juce::Point<float> centre, float radius)
    {
        g.setColour (Theme::accent);
        g.fillEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (centre));
        g.setColour (Theme::window);
        g.drawEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (centre), 2.0f);
    }
}

// ===== DirectionDial =====================================================================

DirectionDial::DirectionDial (HRIRConvolverProcessor& p)
    : processor (p),
      azimuthAttachment (*p.parameters.getParameter ("azimuth"), [this] (float) { repaint(); })
{
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTitle ("Direction");
}

void DirectionDial::paint (juce::Graphics& g)
{
    const auto area   = getLocalBounds().toFloat().reduced (2.0f);
    const auto centre = area.getCentre();
    const float radius = area.getWidth() / 2.0f;

    g.setColour (Theme::stage.brighter (0.05f));
    g.fillEllipse (area.reduced (radius * 0.08f));
    g.setColour (Theme::track);
    g.drawEllipse (area.reduced (radius * 0.08f), 3.0f);

    // Ticks at front, left, back, right.
    g.setColour (Theme::selected.brighter (0.15f));
    for (int i = 0; i < 4; ++i)
    {
        const float a = juce::MathConstants<float>::halfPi * (float) i;
        g.drawLine ({ centre.getPointOnCircumference (radius * 0.98f, a),
                      centre.getPointOnCircumference (radius * 0.86f, a) }, 2.0f);
    }

    // Azimuth 0 = front (up), 90 = left. JUCE angles go clockwise from 12 o'clock, so negate.
    const float azimuth = processor.getSourcePosition().azimuth;
    const auto dot = centre.getPointOnCircumference (radius * 0.67f, -juce::degreesToRadians (azimuth));

    g.setColour (Theme::accent.withAlpha (0.45f));
    g.drawLine ({ centre, dot }, 2.0f);
    drawHead (g, centre, radius * 0.15f);
    drawSourceDot (g, dot, radius * 0.12f);

    if (hasKeyboardFocus (false))
    {
        g.setColour (Theme::accent.withAlpha (0.6f));
        g.drawEllipse (area, 1.5f);
    }
}

void DirectionDial::setFromMouse (juce::Point<float> position)
{
    // The angle from the centre to the mouse: up = 0 degrees, left = 90.
    const auto delta = position - getLocalBounds().toFloat().getCentre();
    float azimuth = juce::radiansToDegrees (std::atan2 (-delta.x, -delta.y));
    if (azimuth < 0.0f)
        azimuth += 360.0f;
    azimuthAttachment.setValueAsPartOfGesture ((float) (juce::roundToInt (azimuth) % 360));
}

void DirectionDial::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    azimuthAttachment.beginGesture();
    setFromMouse (e.position);
}

void DirectionDial::mouseDrag (const juce::MouseEvent& e)   { setFromMouse (e.position); }
void DirectionDial::mouseUp (const juce::MouseEvent&)       { azimuthAttachment.endGesture(); }
void DirectionDial::mouseDoubleClick (const juce::MouseEvent&) { azimuthAttachment.setValueAsCompleteGesture (0.0f); }

bool DirectionDial::keyPressed (const juce::KeyPress& key)
{
    const int step = key.isKeyCode (juce::KeyPress::upKey) || key.isKeyCode (juce::KeyPress::leftKey)    ?  5
                   : key.isKeyCode (juce::KeyPress::downKey) || key.isKeyCode (juce::KeyPress::rightKey) ? -5 : 0;
    if (step == 0)
        return false;

    const int azimuth = juce::roundToInt (processor.getSourcePosition().azimuth);
    azimuthAttachment.setValueAsCompleteGesture ((float) ((azimuth + step + 360) % 360));
    return true;
}

// ===== XYPad =============================================================================

XYPad::XYPad (HRIRConvolverProcessor& p)
    : processor (p),
      xAttachment (*p.parameters.getParameter ("sourceX"), [this] (float) { repaint(); }),
      yAttachment (*p.parameters.getParameter ("sourceY"), [this] (float) { repaint(); })
{
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    setTitle ("Source position");
}

float XYPad::pixelsPerMetre() const
{
    // The whole room fits into the pad, with a small margin.
    const auto room = processor.getRoomSize();
    const float inner = (float) getWidth() - 20.0f;
    return std::min (inner / room.width, inner / room.length);
}

void XYPad::paint (juce::Graphics& g)
{
    const auto area   = getLocalBounds().toFloat().reduced (0.5f);
    const auto centre = area.getCentre();
    const auto room   = processor.getRoomSize();
    const auto source = processor.getSourcePosition();
    const float s = pixelsPerMetre();

    g.setColour (Theme::stage.brighter (0.05f));
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (Theme::track);
    g.drawRoundedRectangle (area, 10.0f, 1.0f);

    // Centre cross, then the room outline.
    g.drawLine (centre.x, area.getY() + 8, centre.x, area.getBottom() - 8, 1.0f);
    g.drawLine (area.getX() + 8, centre.y, area.getRight() - 8, centre.y, 1.0f);
    g.setColour (Theme::selected.brighter (0.15f));
    g.drawRoundedRectangle (juce::Rectangle<float> (room.width * s, room.length * s).withCentre (centre), 3.0f, 1.0f);

    // x = right, y = front (up on the screen).
    const juce::Point<float> dot { centre.x + source.x * s, centre.y - source.y * s };
    g.setColour (Theme::accent.withAlpha (0.25f));
    g.drawVerticalLine (juce::roundToInt (dot.x), area.getY() + 8, area.getBottom() - 8);
    g.drawHorizontalLine (juce::roundToInt (dot.y), area.getX() + 8, area.getRight() - 8);

    drawHead (g, centre, 5.0f);
    drawSourceDot (g, dot, 7.0f);

    if (hasKeyboardFocus (false))
    {
        g.setColour (Theme::accent.withAlpha (0.6f));
        g.drawRoundedRectangle (area, 10.0f, 1.5f);
    }
}

void XYPad::setPosition (float x, float y)
{
    const auto room = processor.getRoomSize();
    xAttachment.setValueAsPartOfGesture (juce::jlimit (-room.width  / 2 + 0.2f, room.width  / 2 - 0.2f, x));
    yAttachment.setValueAsPartOfGesture (juce::jlimit (-room.length / 2 + 0.2f, room.length / 2 - 0.2f, y));
}

void XYPad::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    xAttachment.beginGesture();
    yAttachment.beginGesture();
    mouseDrag (e);
}

void XYPad::mouseDrag (const juce::MouseEvent& e)
{
    const auto centre = getLocalBounds().toFloat().getCentre();
    const float s = pixelsPerMetre();
    setPosition ((e.position.x - centre.x) / s, (centre.y - e.position.y) / s);
}

void XYPad::mouseUp (const juce::MouseEvent&)
{
    xAttachment.endGesture();
    yAttachment.endGesture();
}

bool XYPad::keyPressed (const juce::KeyPress& key)
{
    float dx = 0.0f, dy = 0.0f;
    if      (key.isKeyCode (juce::KeyPress::leftKey))  dx = -0.1f;
    else if (key.isKeyCode (juce::KeyPress::rightKey)) dx =  0.1f;
    else if (key.isKeyCode (juce::KeyPress::upKey))    dy =  0.1f;
    else if (key.isKeyCode (juce::KeyPress::downKey))  dy = -0.1f;
    else return false;

    const auto source = processor.getSourcePosition();
    xAttachment.beginGesture();
    yAttachment.beginGesture();
    setPosition (source.x + dx, source.y + dy);
    xAttachment.endGesture();
    yAttachment.endGesture();
    return true;
}
