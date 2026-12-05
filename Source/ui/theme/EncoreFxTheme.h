// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

// The FX Units' tokens (theme::fx): Encore's own effects, drawn from rendered art
// (Resources/ui/fx/<unit>/) plus the live UI on top. Only the files that draw FX Units
// include this, as EncoreAmpTheme.h does for the amps. Design: docs/design/reference/fx-*-README.md.
// Shared pieces reuse EncoreTheme.h: chips (chipAmberBg/Text for NOT HERE and HOT, chipExpBg/Text
// for EXP n, chipOffBg/Text for OFF), buttons, menus, the segmented control, focus (accent, 2 px).

#include <juce_graphics/juce_graphics.h>

namespace encore::theme::fx
{
//==============================================================================
// Every FX Unit
namespace colour
{
    // Response curves (the G7's curve; the Q24's EqCurve adds band colours at U3)
    constexpr juce::uint32 curveWell        = 0xff0E0E10;   // the curve's well (as the kit's "well")
    constexpr juce::uint32 curveWellBorder  = 0xff050506;
    constexpr juce::uint32 curveGrid        = 0xff1F1F24;   // vertical lines at the bands' frequencies
    constexpr juce::uint32 curveZero        = 0xff3A3A40;   // the 0 dB line
    constexpr juce::uint32 curveLine        = 0xffF2F2F4;   // the response, 2 px
    constexpr juce::uint32 curveFill        = 0x1AC7CACD;   // under the response, to 0 dB (#C7CACD at 10 %)
    constexpr juce::uint32 curveLabel       = 0xff8C8C93;   // 100 ... 6.4k, ±15 dB (9.5 px, tabular)
    constexpr juce::uint32 curvePoint       = 0xffC7CACD;   // a band's point
    constexpr juce::uint32 curvePointActive = 0xffFFFFFF;   // under the mouse, or being dragged
    constexpr juce::uint32 curvePointRing   = 0xff0A0A0B;   // 1 px round every point
    constexpr juce::uint32 expBlue          = 0xff6EA5FA;   // a band / fader on an expression pedal: point, fader cap line, inspector bar
    constexpr juce::uint32 expBlueActive    = 0xffA9CBFF;   // the same under the mouse or dragged
    constexpr juce::uint32 readoutFill      = 0xFA232327;   // the drag readout ("800 Hz · +7.5 dB · EXP 2"), as menus
    constexpr juce::uint32 readoutBorder    = 0xff3A3A3F;
    constexpr juce::uint32 readoutText      = 0xffF2F2F4;

    // The Stage stomp's mini curve (an EQ's stomp widget)
    constexpr juce::uint32 miniCurveWell    = 0xff0E0E10;
    constexpr juce::uint32 miniCurveZero    = 0xff2A2A30;
    constexpr juce::uint32 miniCurveLine    = 0xffF2F2F4;   // 1.6 px; the whole curve at 45 % when the stomp is off

    // Inspector bars (Parameters: value · pedal)
    constexpr juce::uint32 paramBarTrack    = 0xff0E0E10;
    constexpr juce::uint32 paramBarZero     = 0xff3A3A40;
    constexpr juce::uint32 paramBar         = 0xffA3A3AA;   // expBlue when the parameter is on an expression pedal

    // Add block menu: the family sub-headers under FX UNITS
    constexpr juce::uint32 menuSubHeader    = 0xff8C8C93;   // "Dynamics", "Filter & EQ" (11 px, 600, not caps)
    constexpr juce::uint32 menuFxHeader     = 0xffC4C4C9;   // "FX UNITS" (the section header, a step brighter)

    // A unit that's off (asleep): its face drawn at this brightness and saturation
    constexpr float offBrightness = 0.55f;
    constexpr float offSaturation = 0.70f;
    constexpr float offCurveAlpha = 0.45f;                  // the curve and the stomp's mini curve when off
}

namespace size
{
    constexpr int   headerButton      = 18;   // block-header buttons (Preset, A, B, Curve, Load capture…): the kit's small button
    constexpr int   abButtonWidth     = 22;   // A and B
    constexpr int   curvePointDot     = 11;
    constexpr int   curvePointGrab    = 26;   // mouse
    constexpr int   curvePointTouch   = 44;   // touch (Adrian, 3 Dec)
    constexpr int   focusRingGap      = 3;    // focus ring round a curve point: 3 px out, 2 px wide (accent)
    constexpr int   miniCurveW        = 92;   // the stomp's mini curve
    constexpr int   miniCurveH        = 30;
    constexpr int   menuSubHeaderH    = 20;   // Add block menu family sub-header
    constexpr int   inspectorLabelW   = 106;  // FX Unit inspector label column ("Real pedal clipping" fits)
}

//==============================================================================
// G7 (Pedal EQ). Art: Resources/ui/fx/g7/ at 4x of the face's 160 x 210 px.
namespace g7
{
    constexpr float faceW = 160.0f, faceH = 210.0f;
    constexpr float stageScale = 1.8f;      // in the block stage (or smaller to fit: see fx-g7-README)
    constexpr float tileScale  = 0.4f;      // the 64 x 84 chain tile
    constexpr float artScale   = 4.0f;      // the art's pixels per face px

    // Faders: centre x = faderX0 + faderDx * k; cap centre y = faderZeroY - dB / 15 * faderHalfTravel
    constexpr float faderX0 = 25.75f, faderDx = 15.5f, faderZeroY = 85.0f, faderHalfTravel = 32.56f;
    constexpr float faderHitW = 14.4f, plateTop = 42.0f, plateBottom = 128.0f;
    constexpr float capW = 19.0f, capH = 16.0f;
    constexpr float catchDb = 0.3f;         // within ±0.3 dB a drag lands on 0
    constexpr float catchPx = 10.0f;        // a drag holds at 0 dB for this many screen px (rig test, 5 Dec)

    // LEDs (image drawn centred on the bezel)
    constexpr float powerLedX = 80.0f,  powerLedY = 17.0f, powerLedImage = 46.0f;
    constexpr float hotLedX   = 104.0f, hotLedY   = 14.0f, hotLedImage   = 36.0f;

    // Treadle: frames of geq_treadle(_down)_strip.png, each 160 x 84 face px from y 128
    constexpr float treadleTop = 131.0f, frameTop = 128.0f, frameH = 84.0f;
    constexpr int   treadleFrames = 21;
    constexpr float frameAngle0 = 1.0f, frameAngleStep = -0.5f;   // frame k is at 1.0 - 0.5 k degrees
    constexpr float pressedAngle = -9.0f;
    constexpr int   pressDownMs = 55;       // ease-in
    constexpr int   releaseMs   = 160;      // cubic-bezier(0.3, 1.6, 0.5, 1): to +1.0 deg at 78 ms, back to 0

    // Curve (above the pedal in the block stage)
    constexpr int   curveW = 600, curveH = 104, curveGap = 12;
    constexpr float curveRangeDb = 15.0f;
}

//==============================================================================
// Motion: the G7's treadle is the one animation an FX Unit makes, and only while it moves
// (pressed or released): 55 ms down, 160 ms back. Everything else repaints on change, and the
// curve, caps and LEDs follow live values on the 30 Hz UI timer (theme::motion::uiTimerHz).
} // namespace encore::theme::fx
