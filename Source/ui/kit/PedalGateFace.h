// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "ui/kit/TreadleMotion.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

namespace encore::kit
{

/** The S2 (Pedal Gate) face: the `Pedal` kind `pgate` (docs/design/
    reference/fx-gates-README.md §2-4, geometry/fx-s2-face.json), drawn from
    its rendered art (kit::fxArt, the knobs from kit::ampArt) as the G7's face
    is. Layers, bottom to top: shadow, body, print, slide switches, LEDs, the
    two knobs with their live pointers, the treadle frame.

    The component is the face box (160 x 210 face px) at a scale, plus the
    cast shadow's 32 px round it: boundsFor (scale). It knows no block: the
    owner sets the state and hears the edits through the callbacks.

    Interactive (the block stage): the Threshold and Decay knobs, the Detect
    and Mode switches and the treadle are child components. Only the knobs
    take the keys, and only from a click (kit::clickFocus; U2 correction 1,
    decision 0071's rule); the switches and the treadle are mouse-only (a
    screen reader can press them). The treadle is the G7's motion
    (kit::TreadleMotion).

    Still (a chain tile, Stage): the same picture, no children, no tooltips;
    the owner takes the click. The tile uses the tile treadle (S2 alone).

    Message thread only. */
class PedalGateFace final : public juce::Component
{
public:
    enum class Mode { interactive, still };
    enum Knob { threshold = 0, decay = 1, numKnobs = 2 };

    struct State
    {
        std::array<float, numKnobs> value { 3.0f, 4.0f };   // 0 ... 10
        std::array<int, numKnobs> pedal {};                  // the expression pedal that moves it (0 = none)
        bool guitar = false;           // Detect: Input (up) or Guitar (down)
        bool soft = false;             // Mode: Hard (up) or Soft (down)
        bool on = true;
        bool open = true;              // the gate is open now (GateBlock::isOpen)
        bool thresholdDimmed = false;  // a follower: its Threshold comes from the leader (45 %, Proposed)
        juce::String leaderName;       // the leader's name, for that tooltip ("Pedal Gate 1")

        bool operator== (const State&) const = default;
    };

    explicit PedalGateFace (Mode);
    ~PedalGateFace() override;

    /** Face px to component px (1.8 in the block stage, 0.4 in a tile). */
    void setScale (float faceScale);
    float getScale() const noexcept { return scale; }

    /** The shadow's margin round the face box at a scale, in whole pixels. */
    static float marginFor (float faceScale) noexcept;

    /** The component's size at a scale: the face and its shadow's margin. */
    static juce::Rectangle<int> boundsFor (float faceScale);

    /** Where the face box (160 x 210 face px) sits in this component. */
    juce::Rectangle<float> getFaceArea() const noexcept;

    /** A face rectangle (face px) in this component's coordinates. */
    juce::Rectangle<float> toLocal (juce::Rectangle<float> face) const noexcept;

    /** The chain tile's treadle print (S2 alone, larger). */
    void setTileTreadle (bool shouldUseTile);

    void setState (const State&);
    const State& getState() const noexcept { return state; }

    /** "Threshold", "Decay". */
    static juce::String knobName (int knob);

    /** The value a double-click gives (the engine's defaults: 3.0, 4.0). */
    static float defaultValue (int knob) noexcept;

    /** A knob's pointer angle in degrees (0 up, clockwise): -135 at 0, +135 at 10. */
    static float angleFor (float value) noexcept;

    /** A drag's value: up is more, 250 screen px for the whole 0-10 travel
        (as the amp's knobs, JUCE's rotary drag), 0.1 steps. */
    static float dragValue (float startValue, float dragUpPx) noexcept;

    //==========================================================================
    /** Edits (interactive). A drag or a key turns a knob: onKnobTurned with the
        new value; onKnobDragging (knob or -1) while a drag lasts, for the
        display's readout. */
    std::function<void (int knob, float value)> onKnobTurned;
    std::function<void (int knob)> onKnobDragging;
    std::function<void (bool guitar)> onDetectChanged;
    std::function<void (bool soft)> onModeChanged;
    std::function<void()> onTreadleToggled;

    /** Right-click on a knob: the app's knob menu (expression pedals), aimed at `target`. */
    std::function<void (int knob, juce::Component& target)> onKnobMenu;

    //==========================================================================
    // For tests and the owner's layout.
    juce::Component* getKnob (int knob) const;
    juce::Component* getDetectSwitch() const;
    juce::Component* getModeSwitch() const;
    juce::Component* getTreadle() const;

    float getTreadleAngle() const noexcept     { return motion.getAngle(); }
    bool isTreadleMoving() const noexcept      { return motion.isMoving(); }
    bool isTreadlePressed() const noexcept     { return motion.isPressed(); }
    void holdTreadleForTests()                 { motion.holdForTests(); }
    void releaseTreadleForTests (bool toggle)  { releaseTreadle (toggle); }
    void advanceTreadleForTests (double ms)    { motion.advanceForTests (ms); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class KnobControl;
    class Switch;
    class Treadle;
    friend class KnobControl;
    friend class Switch;
    friend class Treadle;

    void paintLayer (juce::Graphics&, const juce::String& file, juce::Rectangle<float> faceRect, bool dimmable = true) const;
    void paintKnob (juce::Graphics&, int knob) const;
    void paintFrame (juce::Graphics&) const;
    void repaintFace (juce::Rectangle<float> faceRect);
    void repaintTreadle();
    void releaseTreadle (bool toggle);

    const Mode mode;
    float scale = 1.8f;
    bool tileTreadle = false;
    State state;

    std::array<std::unique_ptr<KnobControl>, numKnobs> knobs;
    std::unique_ptr<Switch> detectSwitch, modeSwitch;
    std::unique_ptr<Treadle> treadle;

    TreadleMotion motion { *this, [this] { repaintTreadle(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalGateFace)
};

} // namespace encore::kit
