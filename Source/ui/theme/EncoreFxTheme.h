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
// The gates (U2, 3 Dec): the S2 (Pedal Gate) and the X4 (Studio Gate). Colour roles on every gate
// display (GATE-PLAN decision 32): amber = threshold and OPEN; red = gain reduction; blue = the key
// and the learned noise floor; white / grey = output / input.
namespace gate
{
    namespace colour
    {
        constexpr juce::uint32 threshold      = 0xffE8A93A;   // the threshold line (1.4-1.6 px, dashed 6-7 on, 4-5 off), its label, the THRESHOLD ring and cell
        constexpr juce::uint32 closeLine      = 0x80E8A93A;   // the close line (threshold - hysteresis), 1 px, dashed 2/4
        constexpr juce::uint32 open           = 0xffFFB340;   // the S2's OPEN strip (4 px along the bottom), the stomp's OPEN light
        constexpr juce::uint32 gainReduction  = 0xffD0645A;   // the band hanging from the top (fill at 20 %, edge at 75 %)
        constexpr juce::uint32 grMeterTop     = 0xffD9685E;   // GR meters: gradient from here ...
        constexpr juce::uint32 grMeterBottom  = 0xff7A2E28;   // ... to here
        constexpr juce::uint32 key            = 0xff4FA3FF;   // the key trace (1.2 px), only when the key isn't the gate's own input
        constexpr juce::uint32 floor          = 0xff4FA3FF;   // the learned noise floor, 1 px, dashed 2/3
        constexpr juce::uint32 output         = 0xffF2F2F4;   // the output trace (1.5-1.6 px)
        constexpr juce::uint32 input          = 0xff8C8C93;   // the input trace (1 px)
        constexpr juce::uint32 inputFill      = 0x26C7CACD;   // under the input (#C7CACD at 15 %)
        constexpr juce::uint32 closedShade    = 0x6B000000;   // over spans where the gate turns down more than 3 dB (black at 42 %)
        constexpr juce::uint32 grid           = 0xff1F1F24;   // the -24 / -48 / -72 dB lines
        constexpr juce::uint32 scaleLabel     = 0xff6E6E75;   // their labels (9-9.5 px; on the rack screen #8C8C93, right edge)
        constexpr juce::uint32 legendFill     = 0xD90E0E10;   // behind labels on the display (#0E0E10 at 85 %)
        constexpr juce::uint32 transferDiag   = 0xff2A2A30;   // the transfer curve's 1:1 diagonal (dashed 3/3)
        constexpr juce::uint32 transferWell   = 0xff0A0A0C;
    }
    constexpr float historySeconds = 4.0f;      // the scrolling history (the engine's feed: one frame every 5 ms)
    constexpr float dbBottom = -90.0f;          // the display's dB range: 0 at the top, -90 at the bottom
    constexpr int   s2DisplayW = 600, s2DisplayH = 112, s2DisplayGap = 10, s2OpenStripH = 4, grMeterW = 10;
    constexpr int   x4TransferSize = 132;       // Display look; 110 in the Rack's inset
    constexpr int   x4DisplayMinH = 96;         // the history shrinks to this in a short block stage
    constexpr int   x4KnobSize = 44;            // the Display look's knob row (66 px per cell)
}

//==============================================================================
// The Display look's knob (kit::TickKnob; the X4's knob row, board X4Edit): a 66 px column, the 44 px
// knob (11 ticks, viewBox 64: radius 25 to 30, 1 px, the ends and the top 1.6), the 28 px cap turned
// as a whole (its gradient and drop shadow turn with it), the pointer 2 x 10 from 2 px below its top.
namespace tickKnob
{
    namespace colour
    {
        constexpr juce::uint32 tick      = 0xff6E6E75;
        constexpr juce::uint32 capLight  = 0xff4A4A4F;   // radial from 40 % / 30 % of the cap ...
        constexpr juce::uint32 capDark   = 0xff2A2A2E;   // ... to its farthest corner
        constexpr juce::uint32 capRing   = 0xff0A0A0B;   // 1 px round the cap
        constexpr juce::uint32 capShadow = 0x99000000;   // 0 2 px, blur 3
        constexpr juce::uint32 pointer   = 0xffE8E8EB;
        constexpr juce::uint32 label     = 0xffC4C4C9;
        constexpr juce::uint32 value     = 0xffF2F2F4;
        constexpr juce::uint32 hover     = 0x0FFFFFFF;   // the knob's circle 6 % lighter
    }
    constexpr float cap = 28.0f, pointerW = 2.0f, pointerH = 10.0f, pointerTop = 2.0f;
    constexpr float tickInner = 25.0f, tickOuter = 30.0f, tickBox = 64.0f;
    constexpr float greyedAlpha = 0.4f;   // a control that doesn't apply now (README §1)
    constexpr float dragTravelPx = 250.0f;
}

//==============================================================================
// S2 (Pedal Gate). Art: Resources/ui/fx/s2/ at 4x of the face's 160 x 210 px (the G7's body and treadle).
namespace s2
{
    constexpr float faceW = 160.0f, faceH = 210.0f, stageScale = 1.8f, tileScale = 0.4f, artScale = 4.0f;
    // Knobs: Resources/ui/amp_sprites/knob_black.png at 38 px, centres (48, 84) and (112, 84); only the pointer turns
    constexpr float knobSize = 38.0f, thresholdKnobX = 48.0f, decayKnobX = 112.0f, knobY = 84.0f;
    constexpr float pointerFrom = 8.4f, pointerTo = 17.4f, pointerW = 1.6f;   // from the centre, face px
    constexpr float knobAngleMin = -135.0f, knobAngleMax = 135.0f;            // knob 0 ... 10
    constexpr juce::uint32 pointer = 0xffF2F2EE, pointerExp = 0xff5AA2FF;    // white; blue on an expression pedal
    constexpr float knobHitDiameter = 37.8f;                                  // 68 px at 1.8
    constexpr float dimmedAlpha = 0.45f;                                      // a follower's Threshold knob
    // Mini switches (pgate_slide_up/down.png, 9 x 15): Detect at (15, 9), Mode at (136, 9); hit 14.4 x 20 face px round each
    constexpr float detectX = 15.0f, modeX = 136.0f, switchY = 9.0f;
    // LEDs (46 x 46 images, centred on the bezels): ON red at (68, 17), OPEN amber at (92, 17)
    constexpr float onLedX = 68.0f, openLedX = 92.0f, ledY = 17.0f, ledImage = 46.0f;
    // Treadle: as g7 (frames, angles, timings): pgate_treadle(_down)_strip.png
}

//==============================================================================
// X4 (Studio Gate), look Rack: the 6U face (design/RACK-GUIDELINE.md). Art: Resources/ui/fx/x4/.
namespace x4
{
    constexpr float faceW = 864.0f, faceH = 477.0f, artScale = 2.0f;   // x4_face.png; the tile x4_tile.png is 151 x 84 at 4x
    namespace colour
    {
        constexpr juce::uint32 printLabel = 0xffB9C6D8;   // MODE, KEY, GR ... (8.5 px bold, tracked 0.16 em)
        constexpr juce::uint32 printModel = 0xffDCE4EE;   // X4 (11 px ExtraBold, tracked 0.2 em)
        constexpr juce::uint32 keyText    = 0xffE6E7EA;   // key caps' labels (8.5 px bold, tracked 0.1 em)
        constexpr juce::uint32 ringLit    = 0xffE6E7EA;   // the six encoders' LED rings
        constexpr juce::uint32 ringUnlit  = 0xff1B2433;   // also a control that doesn't apply now (all dots unlit)
        constexpr juce::uint32 ringThreshold = 0xffE8A93A;
        constexpr juce::uint32 keyLedRed   = 0xffFF3B30;  // a lit key (mode, page, PEAK/RMS, LINK, ON)
        constexpr juce::uint32 keyLedBlue  = 0xff4FA3FF;  // LISTEN
        constexpr juce::uint32 keyLedAmber = 0xffE8A93A;  // LOOK-AHEAD
        constexpr juce::uint32 readoutFill = 0xff0B0C0E;  // readout windows (look-ahead, key)
        constexpr juce::uint32 keyReadout  = 0xff7FC4FF;  // the key's name in its readout
        constexpr juce::uint32 screen      = 0xff08090A;
        constexpr juce::uint32 cellName    = 0xff8C8C93;  // encoder cells: name 8.5 px tracked 0.14 em, value 12 px semibold
        constexpr juce::uint32 cellTurning = 0xff2A2B30;  // a cell while its encoder turns
        constexpr juce::uint32 softKeyOn   = 0xff2A2B30;  // screen soft keys (Transfer, the Smart curve pair): on fill
        constexpr juce::uint32 grLadderLow  = 0xffD9685E; // the GR ladder's first five steps
        constexpr juce::uint32 grLadderHigh = 0xffFF453A; // the last three
    }
    constexpr float keyH = 22.0f, keyLed = 6.0f, keySliceTop = 24.0f, keySliceSide = 20.0f;   // rack_key_up/down.png 9-slice (art px), border 6 / 5 CSS px
    constexpr float encoderSize = 46.0f, thresholdSize = 54.0f;                               // knob_silver.png, with a dark 5 px dimple at 22 % from the top
    constexpr float encoderY = 417.0f, thresholdX = 764.5f, thresholdY = 407.0f;              // encoder i at x = 44 + 110.83 (i + 0.5)
    constexpr int   ringDots = 15;  constexpr float ringSweep = 270.0f;                        // dots from -135 to +135 degrees
    constexpr float ringRadius = 29.0f, ringDot = 1.8f;                                        // round the 46 px encoder (66 px box)
    constexpr float ringRadiusBig = 35.15f, ringDotBig = 2.0f;                                 // round THRESHOLD (80 px box)
    constexpr float grSteps[] = { 3.0f, 6.0f, 10.0f, 15.0f, 20.0f, 30.0f, 45.0f, 60.0f };      // the GR ladder: a 6 px LED lights at each dB of reduction
    constexpr float screenX = 44.0f, screenY = 104.0f, screenW = 776.0f, screenH = 266.0f, cellStripH = 44.0f;
}

//==============================================================================
// Motion: the treadle (G7, S2) is the one animation an FX Unit makes, and only while it moves
// (pressed or released): 55 ms down, 160 ms back. Everything else repaints on change, and the
// curve, caps and LEDs follow live values on the 30 Hz UI timer (theme::motion::uiTimerHz).
} // namespace encore::theme::fx
