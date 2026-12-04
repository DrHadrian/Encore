// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

namespace encore::kit
{

/** The G7's response curve (fx-g7-README §4, fx-g7-face.json "curve"): a
    600 x 104 well above the pedal, 20 Hz - 20 kHz across, ±15 dB, the
    response (Input + the seven bands + Level: the owner computes it with
    dsp::responseDb) and a point per band at its frequency and gain.

    A sibling of kit::EqCurve (the outputs' ±12 dB curve), not a grown one:
    the Studio EQ's grown EqCurve (bands, ghost, zoom, analyzer, piano)
    comes with U3.

    Points: 11 px dots, grabbed within 26 px with a mouse and 44 px with a
    touch press; white under the mouse or dragged, EXP blue on an expression
    pedal; a focus ring 2 px, 3 px out. Drag up and down (the 0 dB catch, as
    the faders), double-click for 0 dB, the faders' keys, right-click for the
    expression menu. While a point (or its fader) is dragged, the readout
    ("800 Hz · +7.5 dB · EXP 2") sits at the top. Off: the whole curve at 45 %.

    The paths are built when the response or the size changes, never in
    paint(). Message thread only. */
class PedalEqCurve final : public juce::Component
{
public:
    static constexpr int numPoints = 7;

    struct Point
    {
        double frequency = 1000.0;
        float gainDb = 0.0f;     // the band's own gain (the fader)
        float shownDb = 0.0f;    // where the dot sits: gain + Level + Input
        int pedal = 0;           // the expression pedal that moves it (0 = none)

        bool operator== (const Point&) const = default;
    };

    PedalEqCurve();
    ~PedalEqCurve() override;

    /** dB at frequencies from 20 Hz to 20 kHz, evenly spaced in log. */
    void setResponse (std::vector<float> decibels);
    static double frequencyAt (int index, int numPointsInResponse) noexcept;

    void setPoints (const std::array<Point, numPoints>&);
    const std::array<Point, numPoints>& getPoints() const noexcept { return points; }

    void setOn (bool);

    /** The readout above point `index` (a band's fader is dragged), or -1. */
    void setReadoutFor (int index);
    juce::String getReadoutText() const;

    /** x and y of a frequency and a level in this component (the face.json mapping). */
    float xForFrequency (double hz) const noexcept;
    float yForDb (float db) const noexcept;

    /** Edits: a point dragged or keyed to a new gain; dragging starts (index) and ends (-1). */
    std::function<void (int index, float gainDb)> onPointMoved;
    std::function<void (int index)> onPointDragging;
    std::function<void (int index, juce::Component& target)> onPointMenu;

    juce::Component* getPoint (int index) const;

    /** The grab radius now: 13 px (26 across) with a mouse, 22 (44) for a touch press. */
    static float grabRadius (bool touch) noexcept;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Handle;
    friend class Handle;

    void rebuild();
    void layOutHandles();

    std::vector<float> response;
    std::array<Point, numPoints> points {};
    std::array<std::unique_ptr<Handle>, numPoints> handles;
    bool on = true;
    int readout = -1;
    juce::Path curve, fill;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalEqCurve)
};

} // namespace encore::kit
