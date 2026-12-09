// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/TreadleMotion.h"

#include "ui/theme/EncoreFxTheme.h"

namespace encore::kit
{

namespace g7 = theme::fx::g7;   // the treadle's frames, angles and timings (the S2 uses the G7's)

TreadleMotion::TreadleMotion (juce::Component& o, std::function<void()> changed)
    : owner (o), onFrameChanged (std::move (changed))
{
}

float TreadleMotion::cubicBezier (float x1, float y1, float x2, float y2, float x) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, x);

    // Solve x(t) = x for t (x is monotonic for x1, x2 in [0, 1]), then y(t).
    auto bez = [] (float a, float b, float t)
    {
        const auto u = 1.0f - t;
        return 3.0f * u * u * t * a + 3.0f * u * t * t * b + t * t * t;
    };

    float lo = 0.0f, hi = 1.0f, t = x;

    for (int i = 0; i < 40; ++i)
    {
        t = 0.5f * (lo + hi);
        (bez (x1, x2, t) < x ? lo : hi) = t;
    }

    return bez (y1, y2, t);
}

int TreadleMotion::frameForAngle (float degrees) noexcept
{
    return juce::jlimit (0, g7::treadleFrames - 1, juce::roundToInt ((g7::frameAngle0 - degrees) / -g7::frameAngleStep));
}

double TreadleMotion::nowMs() const
{
    return testClockMs >= 0.0 ? testClockMs : juce::Time::getMillisecondCounterHiRes();
}

void TreadleMotion::holdForTests()
{
    if (testClockMs < 0.0)
        testClockMs = 0.0;

    press();
}

void TreadleMotion::advanceForTests (double ms)
{
    if (testClockMs < 0.0)
        testClockMs = juce::Time::getMillisecondCounterHiRes();   // from the real clock a press started on

    testClockMs += ms;
    step (testClockMs);
}

void TreadleMotion::press()
{
    pressed = true;
    fromAngle = angle;
    startMs = nowMs();
    start();

    if (onFrameChanged != nullptr)
        onFrameChanged();
}

void TreadleMotion::release()
{
    pressed = false;
    fromAngle = angle;
    startMs = nowMs();
    start();

    if (onFrameChanged != nullptr)
        onFrameChanged();
}

void TreadleMotion::start()
{
    moving = true;

    if (testClockMs < 0.0 && vblank.isEmpty())
        vblank = juce::VBlankAttachment (&owner, [this] (double) { step (nowMs()); });
}

void TreadleMotion::stopSoon()
{
    moving = false;

    // Not from inside its own callback: let go of the attachment afterwards.
    juce::MessageManager::callAsync ([safe = juce::WeakReference<TreadleMotion> (this)]
    {
        if (safe != nullptr && ! safe->moving)
            safe->vblank = {};
    });
}

void TreadleMotion::step (double now)
{
    if (! moving)
        return;

    const auto elapsed = (float) (now - startMs);
    const auto old = frameForAngle (angle);

    if (pressed)
    {
        const auto t = elapsed / (float) g7::pressDownMs;
        angle = fromAngle + (g7::pressedAngle - fromAngle) * cubicBezier (0.42f, 0.0f, 1.0f, 1.0f, t);

        if (t >= 1.0f)
        {
            angle = g7::pressedAngle;
            stopSoon();   // held down: stays at -9 until released
        }
    }
    else
    {
        const auto t = elapsed / (float) g7::releaseMs;
        angle = fromAngle * (1.0f - cubicBezier (0.3f, 1.6f, 0.5f, 1.0f, t));

        if (t >= 1.0f)
        {
            angle = 0.0f;
            stopSoon();
        }
    }

    if ((frameForAngle (angle) != old || ! moving) && onFrameChanged != nullptr)
        onFrameChanged();
}

} // namespace encore::kit
