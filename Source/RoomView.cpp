#include "RoomView.h"
#include "PluginLookAndFeel.h"
#include "RoomAcoustics.h"

namespace
{
    juce::RangedAudioParameter& parameter (HRIRConvolverProcessor& p, const char* id)
    {
        return *p.parameters.getParameter (id);
    }

    float easeInOutCubic (float k)
    {
        return k < 0.5f ? 4.0f * k * k * k : 1.0f - std::pow (-2.0f * k + 2.0f, 3.0f) / 2.0f;
    }

    // A dashed version of a path (JUCE turns the dashes into a filled shape).
    void strokeDashed (juce::Graphics& g, const juce::Path& path, float dash, float gap)
    {
        const float pattern[] = { dash, gap };
        juce::Path dashed;
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, path, pattern, 2);
        g.fillPath (dashed);
    }
}

RoomView::RoomView (HRIRConvolverProcessor& p)
    : processor (p),
      azimuthAttachment  (parameter (p, "azimuth"),  [] (float) {}),
      distanceAttachment (parameter (p, "distance"), [] (float) {}),
      xAttachment        (parameter (p, "sourceX"),  [] (float) {}),
      yAttachment        (parameter (p, "sourceY"),  [] (float) {})
{
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

void RoomView::setTopView (bool top)
{
    animationFrom  = t;
    targetT        = top ? 1.0f : 0.0f;
    animationStart = juce::Time::getMillisecondCounterHiRes();
    animating      = true;

    // Turn the shortest way back to "front is up" (e.g. from 350 degrees go to 360, not to 0).
    spinDegrees = std::fmod (std::fmod (spinDegrees, 360.0f) + 540.0f, 360.0f) - 180.0f;
}

void RoomView::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) (now - lastTick) / 1000.0f;
    lastTick = now;

    if (animating)
    {
        const float k = juce::jlimit (0.0f, 1.0f, (float) (now - animationStart) / 700.0f);
        t = animationFrom + (targetT - animationFrom) * easeInOutCubic (k);
        if (k >= 1.0f)
        {
            t = targetT;
            animating = false;
        }
    }
    else if (! isTopView() && drag == Drag::none)
    {
        spinDegrees += 6.0f * dt;                 // slow spin: one turn per minute
    }

    repaint();                                    // also follows automation of the source
}

float RoomView::earHeight() const
{
    return RoomAcoustics::earHeight (processor.getRoomSize().height);
}

float RoomView::topScale() const
{
    const auto room = processor.getRoomSize();
    return std::min (((float) getWidth() - 80.0f) / room.width, ((float) getHeight() - 78.0f) / room.length);
}

float RoomView::roomScale() const
{
    const auto room = processor.getRoomSize();
    return 310.0f * ((float) getWidth() / 560.0f) / std::hypot (room.width, room.length, room.height * 0.6f);
}

RoomView::Camera RoomView::makeCamera() const
{
    const auto room = processor.getRoomSize();
    const float spin  = std::fmod (std::fmod (spinDegrees, 360.0f) + 540.0f, 360.0f) - 180.0f;
    const float yaw   = juce::degreesToRadians ((1.0f - t) * spin);                  // 0 in the top view
    const float pitch = juce::degreesToRadians (pitchDegrees + t * (90.0f - pitchDegrees));  // 90 = from above

    Camera c;
    c.cosYaw = std::cos (yaw);     c.sinYaw = std::sin (yaw);
    c.cosPitch = std::cos (pitch); c.sinPitch = std::sin (pitch);
    c.scale = roomScale() + (topScale() - roomScale()) * t;
    c.viewDistance = 2.4f * std::max ({ room.width, room.length, room.height });
    c.perspective = 1.0f - t;
    c.centre = { (float) getWidth() / 2.0f, (float) getHeight() * 0.476f + (1.0f - t) * 10.0f };
    c.yMiddle = room.height / 2.0f * (1.0f - t);
    return c;
}

RoomView::Projected RoomView::Camera::project (float x, float y, float z) const
{
    // 1. Turn around the vertical axis (yaw).
    const float xr = x * cosYaw + z * sinYaw;
    const float zr = -x * sinYaw + z * cosYaw;
    const float yr = y - yMiddle;

    // 2. Tilt (pitch): "up" on the screen, and how far away from the camera (depth).
    const float up    = yr * cosPitch + zr * sinPitch;
    const float depth = zr * cosPitch - yr * sinPitch;

    // 3. Perspective: further away = smaller. Faded out for the flat top view.
    const float k = scale * (1.0f - perspective + perspective * viewDistance / (viewDistance + depth));
    return { { centre.x + xr * k, centre.y - up * k }, depth, k };
}

void RoomView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto room   = processor.getRoomSize();
    const auto source = processor.getSourcePosition();
    const auto camera = makeCamera();
    const auto P = [&camera] (float x, float y, float z) { return camera.project (x, y, z); };
    const float hw = room.width / 2.0f, hl = room.length / 2.0f, H = room.height, ear = earHeight();

    // Background with a soft glow in the middle.
    g.setGradientFill (juce::ColourGradient (Theme::stageGlow, bounds.getCentreX(), bounds.getHeight() * 0.55f,
                                             Theme::stage, bounds.getCentreX() + bounds.getWidth() * 0.6f,
                                             bounds.getHeight() * 0.55f, true));
    g.fillRoundedRectangle (bounds, 12.0f);

    // ---- The room: vertical lines on all four walls + floor and ceiling outline --------
    // Lines on the far side are dimmer, so you can see the depth.
    juce::Path farLines, nearLines;
    const float far = 0.15f * std::max (room.width, room.length);
    const auto addLine = [&] (Projected a, Projected b, bool isFar)
    {
        auto& path = isFar ? farLines : nearLines;
        path.startNewSubPath (a.point);
        path.lineTo (b.point);
    };
    const auto wallLine = [&] (float x, float z) { addLine (P (x, 0, z), P (x, H, z), P (x, H / 2, z).depth > far); };

    const float longest = std::max (room.width, room.length);
    const int linesAcross = std::max (4, juce::roundToInt (room.width  / longest * 16.0f));
    const int linesAlong  = std::max (4, juce::roundToInt (room.length / longest * 16.0f));
    for (int i = 0; i <= linesAcross; ++i)
    {
        const float x = -hw + room.width * (float) i / (float) linesAcross;
        wallLine (x, hl);
        wallLine (x, -hl);
    }
    for (int j = 1; j < linesAlong; ++j)
    {
        const float z = -hl + room.length * (float) j / (float) linesAlong;
        wallLine (hw, z);
        wallLine (-hw, z);
    }
    const float corners[4][2] = { { -hw, -hl }, { hw, -hl }, { hw, hl }, { -hw, hl } };
    for (bool isFloor : { true, false })
        for (int i = 0; i < 4; ++i)
        {
            const float y = isFloor ? 0.0f : H;
            const auto* a = corners[i];
            const auto* b = corners[(i + 1) % 4];
            const bool isFar = isFloor && P ((a[0] + b[0]) / 2, y, (a[1] + b[1]) / 2).depth > far;
            addLine (P (a[0], y, a[1]), P (b[0], y, b[1]), isFar);
        }

    g.setColour (Theme::text.withAlpha (0.3f + 0.55f * t));
    g.strokePath (farLines, juce::PathStrokeType (1.1f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));

    // ---- Critical distance: a ring around the listener at ear height ------------------
    const float criticalDistance = processor.getCriticalDistance();
    juce::Path ring;
    for (int i = 0; i < 64; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 64.0f;
        const auto p = P (criticalDistance * std::cos (a), ear, criticalDistance * std::sin (a)).point;
        i == 0 ? ring.startNewSubPath (p) : ring.lineTo (p);
    }
    ring.closeSubPath();
    g.setColour (Theme::accent.withAlpha (0.06f));
    g.fillPath (ring);
    g.setColour (Theme::accent.withAlpha (0.45f));
    strokeDashed (g, ring, 4.0f, 5.0f);

    // ---- Listener and source -----------------------------------------------------------
    const auto listener = P (0, ear, 0);
    const auto src      = P (source.x, ear, source.y);
    const auto srcFloor = P (source.x, 0, source.y);

    if (t < 1.0f)    // in 3D: a dashed line from the source down to the floor (shows its height)
    {
        juce::Path drop;
        drop.startNewSubPath (src.point);
        drop.lineTo (srcFloor.point);
        g.setColour (Theme::accent.withAlpha (0.7f * (1.0f - t)));
        strokeDashed (g, drop, 2.0f, 3.0f);
    }

    // Early reflections: source -> point(s) on the wall(s) -> listener, one path per image.
    // Paths via floor or ceiling only in 3D (from above they'd lie on other lines);
    // 2nd order (two walls) fainter, they are quieter too.
    if (processor.hasEarlyReflections())
    {
        const int maxOrder = processor.hasSecondOrder() ? 2 : 1;
        juce::Path paths[2][2];     // [order - 1][vertical]
        const auto images = RoomAcoustics::imageSources (source.x, source.y, room.width, room.length, H, ear);
        for (int i = 0; i < RoomAcoustics::numImages; ++i)
        {
            const auto& image = images[(size_t) i];
            if (image.order > maxOrder)
                continue;
            const bool isVertical = RoomAcoustics::isVertical (i);
            auto& path = paths[image.order - 1][isVertical ? 1 : 0];
            path.startNewSubPath (src.point);
            for (int h = 0; h < image.order; ++h)
            {
                const auto& hit = image.hits[(size_t) h];
                const auto onWall = P (hit.x, hit.z, hit.y).point;
                path.lineTo (onWall);
                const float dotAlpha = (image.order == 1 ? 0.5f : 0.3f) * (isVertical ? 1.0f - t : 1.0f);
                g.setColour (Theme::accent.withAlpha (dotAlpha));
                g.fillEllipse (juce::Rectangle<float> (image.order == 1 ? 5.0f : 4.0f, image.order == 1 ? 5.0f : 4.0f)
                                   .withCentre (onWall));
            }
            path.lineTo (listener.point);
        }
        for (int order = 0; order < 2; ++order)
        {
            const float alpha = order == 0 ? 0.22f : 0.1f;
            g.setColour (Theme::accent.withAlpha (alpha));
            g.strokePath (paths[order][0], juce::PathStrokeType (1.0f));
            g.setColour (Theme::accent.withAlpha (alpha * (1.0f - t)));
            g.strokePath (paths[order][1], juce::PathStrokeType (1.0f));
        }
    }

    g.setColour (Theme::text.withAlpha (0.3f));
    g.drawLine ({ listener.point, src.point }, 1.0f);

    // The listener at real size (head radius 11 cm), so a hall looks big.
    const float headRadius = std::max (1.5f, 0.11f * listener.pixelsPerMetre);
    if (t < 1.0f)    // in 3D: a bust (torso + head), built from room points so it turns with the room
    {
        const auto at = [&] (float x, float y) { return P (x, y, 0).point; };
        juce::Path torso;
        torso.startNewSubPath (at (-0.17f, ear - 0.75f));
        torso.lineTo (at (-0.22f, ear - 0.28f));
        torso.quadraticTo (at (-0.2f, ear - 0.18f), at (-0.06f, ear - 0.16f));
        torso.lineTo (at (0.06f, ear - 0.16f));
        torso.quadraticTo (at (0.2f, ear - 0.18f), at (0.22f, ear - 0.28f));
        torso.lineTo (at (0.17f, ear - 0.75f));
        torso.closeSubPath();

        const float alpha = 1.0f - t;
        g.setColour (Theme::selected.withMultipliedAlpha (alpha));
        g.fillPath (torso);
        g.setColour (Theme::textDim.withAlpha (alpha));
        g.strokePath (torso, juce::PathStrokeType (1.0f));
        g.setColour (Theme::head.withAlpha (alpha));
        g.fillEllipse (juce::Rectangle<float> (headRadius * 2, headRadius * 2).withCentre (listener.point));
    }
    if (t > 0.0f)    // from above: a head with a nose (which way is front)
    {
        const auto c = listener.point;
        juce::Path nose;
        nose.addTriangle (c.x - headRadius * 0.38f, c.y - headRadius * 0.85f,
                          c.x, c.y - headRadius * 1.55f,
                          c.x + headRadius * 0.38f, c.y - headRadius * 0.85f);
        g.setColour (Theme::head.withAlpha (t));
        g.fillPath (nose);
        g.fillEllipse (juce::Rectangle<float> (headRadius * 2, headRadius * 2).withCentre (c));
    }

    const float dotRadius = 7.0f + 4.0f * t;
    g.setColour (Theme::accent.withAlpha (0.12f));
    g.fillEllipse (juce::Rectangle<float> (44.0f, 44.0f).withCentre (src.point));
    g.setColour (Theme::accent);
    g.fillEllipse (juce::Rectangle<float> (dotRadius * 2, dotRadius * 2).withCentre (src.point));
    g.setColour (Theme::window);
    g.drawEllipse (juce::Rectangle<float> (dotRadius * 2, dotRadius * 2).withCentre (src.point), 2.0f);

    g.setColour (Theme::text.withAlpha (0.85f));
    g.strokePath (nearLines, juce::PathStrokeType (1.3f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));

    // ---- Labels ------------------------------------------------------------------------
    g.setFont (juce::FontOptions (11.0f));
    const auto label = [&g] (const juce::String& text, juce::Point<float> centre, juce::Colour colour,
                             juce::Justification justification = juce::Justification::centred)
    {
        g.setColour (colour);
        g.drawText (text, juce::Rectangle<float> (160.0f, 16.0f).withCentre (centre), justification);
    };

    const auto frontEdge = P (0, H, hl).point;          // top edge of the front wall
    label ("front", { frontEdge.x, std::max (14.0f, frontEdge.y - 8.0f) }, Theme::textDim);

    if (t > 0.0f)
        label ("critical distance " + juce::String (criticalDistance, 2) + " m",
               { listener.point.x, listener.point.y - criticalDistance * topScale() - 8.0f },
               Theme::accent.withAlpha (0.8f * t));

    if (t >= 1.0f)
    {
        const float s = topScale();
        label (juce::String (room.width, 1) + " m", { listener.point.x, listener.point.y + hl * s + 16.0f }, Theme::textDim);
        label (juce::String (room.length, 1) + " m", { listener.point.x + hw * s + 12.0f + 80.0f, listener.point.y },
               Theme::textDim, juce::Justification::centredLeft);
    }
    else if (t <= 0.0f)
    {
        const auto x = juce::String::fromUTF8 (" × ");
        label (juce::String (room.width, 1) + x + juce::String (room.length, 1) + x + juce::String (room.height, 1) + " m",
               { bounds.getCentreX(), bounds.getBottom() - 18.0f }, Theme::textDim);
    }
}

void RoomView::mouseDown (const juce::MouseEvent& e)
{
    if (t <= 0.0f)
    {
        drag = Drag::orbit;                                  // room view: turn the room
        spinAtDragStart  = spinDegrees;
        pitchAtDragStart = pitchDegrees;
        return;
    }

    const auto source = processor.getSourcePosition();
    const auto dot = makeCamera().project (source.x, earHeight(), source.y).point;
    if (t >= 1.0f && e.position.getDistanceFrom (dot) < 18.0f)
    {
        drag = Drag::source;                                 // top view: move the source
        if (processor.isXYMode()) { xAttachment.beginGesture(); yAttachment.beginGesture(); }
        else                      { azimuthAttachment.beginGesture(); distanceAttachment.beginGesture(); }
    }
}

void RoomView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::orbit)
    {
        // Like grabbing the near wall: drag right = the near side moves right.
        spinDegrees  = spinAtDragStart - (float) e.getDistanceFromDragStartX() * 0.4f;
        pitchDegrees = juce::jlimit (8.0f, 70.0f, pitchAtDragStart + (float) e.getDistanceFromDragStartY() * 0.25f);
    }
    else if (drag == Drag::source)
    {
        moveSourceTo (e.position);
    }
}

void RoomView::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::source)
    {
        if (processor.isXYMode()) { xAttachment.endGesture(); yAttachment.endGesture(); }
        else                      { azimuthAttachment.endGesture(); distanceAttachment.endGesture(); }
    }
    drag = Drag::none;
}

void RoomView::mouseMove (const juce::MouseEvent& e)
{
    bool overSource = false;
    if (t >= 1.0f)
    {
        const auto source = processor.getSourcePosition();
        overSource = e.position.getDistanceFrom (makeCamera().project (source.x, earHeight(), source.y).point) < 18.0f;
    }
    setMouseCursor (t <= 0.0f || overSource ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void RoomView::moveSourceTo (juce::Point<float> screenPoint)
{
    // Top view: screen -> metres (x right, y front), kept inside the room.
    const auto room = processor.getRoomSize();
    const auto centre = makeCamera().centre;
    const float s = topScale();
    const float x = juce::jlimit (-room.width  / 2 + 0.2f, room.width  / 2 - 0.2f, (screenPoint.x - centre.x) / s);
    const float y = juce::jlimit (-room.length / 2 + 0.2f, room.length / 2 - 0.2f, (centre.y - screenPoint.y) / s);

    // Write it to the parameters of the current mode.
    if (processor.isXYMode())
    {
        xAttachment.setValueAsPartOfGesture (x);
        yAttachment.setValueAsPartOfGesture (y);
    }
    else
    {
        float azimuth = juce::radiansToDegrees (std::atan2 (-x, y));
        if (azimuth < 0.0f)
            azimuth += 360.0f;
        azimuthAttachment.setValueAsPartOfGesture ((float) (juce::roundToInt (azimuth) % 360));
        distanceAttachment.setValueAsPartOfGesture (std::max (0.3f, std::hypot (x, y)));
    }
}
