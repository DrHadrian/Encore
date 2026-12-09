// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::kit
{

/** The full-width treadle's press and release, shared by Encore's own pedals
    (the G7, the S2; fx-g7-README §8, fx-gates-README §7): the pressed strip
    from its angle to -9 deg in 55 ms (ease-in), the resting strip back in
    160 ms, cubic-bezier(0.3, 1.6, 0.5, 1), which overshoots to +1.0 deg.
    Driven by a VBlankAttachment on the owner that exists only while it
    moves; `onFrameChanged` asks the owner to repaint the treadle.

    Message thread only. */
class TreadleMotion final
{
public:
    TreadleMotion (juce::Component& owner, std::function<void()> onFrameChanged);

    void press();
    void release();

    float getAngle() const noexcept   { return angle; }
    bool isMoving() const noexcept    { return moving; }
    bool isPressed() const noexcept   { return pressed; }   // the pressed strip (down), else the resting one

    /** The strip's frame the angle shows. */
    int getFrame() const noexcept     { return frameForAngle (angle); }

    /** Which frame of the strip an angle shows (frame k is at 1.0 - 0.5 k degrees). */
    static int frameForAngle (float degrees) noexcept;

    /** cubic-bezier(x1, y1, x2, y2) at progress x (CSS timing functions). */
    static float cubicBezier (float x1, float y1, float x2, float y2, float x) noexcept;

    /** Tests: a clock of their own (from 0 when the press is held), moved by hand. */
    void holdForTests();
    void advanceForTests (double ms);

private:
    void start();
    void stopSoon();
    void step (double now);
    double nowMs() const;

    juce::Component& owner;
    std::function<void()> onFrameChanged;

    bool pressed = false;
    float fromAngle = 0.0f;
    double startMs = 0.0;
    float angle = 0.0f;
    bool moving = false;

    juce::VBlankAttachment vblank;   // only while it moves
    double testClockMs = -1.0;       // >= 0: the tests' clock instead of real time

    JUCE_DECLARE_WEAK_REFERENCEABLE (TreadleMotion)
};

} // namespace encore::kit
