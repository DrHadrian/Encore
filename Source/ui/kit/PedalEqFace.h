// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <optional>

namespace encore::kit
{

/** The G7 (Pedal EQ) face: the `Pedal` kind `geq` (docs/design/reference/
    fx-g7-README.md §2-3, geometry/fx-g7-face.json), drawn from its rendered
    art (kit::fxArt) the way AmpFaceView draws an amp. Layers, bottom to top:
    shadow, body, print, slide switches, caps, LEDs, treadle frame.

    The component is the face box (160 x 210 face px) at a scale, plus the
    cast shadow's 32 px round it: boundsFor (scale). It knows no block: the
    owner sets the state (values, switches, on, HOT, expression marks) and
    hears the edits through the callbacks.

    Interactive (the block stage): eight faders, the Q and Input switches and
    the treadle are child components that take the mouse and accessibility;
    the face paints them (hover, focus) from their state. Only the faders take
    the keys, and only from a click (kit::clickFocus, decision 0071).
    The treadle animates its press and release (55 ms down, 160 ms back,
    README §8) with a VBlankAttachment that exists only while it moves.

    Still (a chain tile, Stage): the same picture, no children, no tooltips;
    the owner takes the click ("no control inside a control"). The tile uses
    the tile treadle (G7 alone).

    Message thread only. */
class PedalEqFace final : public juce::Component
{
public:
    enum class Mode { interactive, still };

    static constexpr int numFaders = 8;   // 100 Hz ... 6.4 kHz, Level

    struct State
    {
        std::array<float, numFaders> db {};      // -15 ... +15
        std::array<int, numFaders> pedal {};     // the expression pedal that moves it (0 = none)
        bool wide = false;                       // Q: Classic / Wide
        int input = 1;                           // 0 Pad, 1 Normal, 2 Boost
        bool on = true;
        bool hot = false;

        bool operator== (const State&) const = default;
    };

    explicit PedalEqFace (Mode);
    ~PedalEqFace() override;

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

    /** The chain tile's treadle print (G7 alone, larger). */
    void setTileTreadle (bool shouldUseTile);

    void setState (const State&);
    const State& getState() const noexcept { return state; }

    /** The names a fader goes by (accessible names, tooltips): "100 Hz" ... "Level". */
    static juce::String faderName (int index);

    /** The 0 dB catch: within ±catchDb a drag lands on 0 (README, fx-g7-face.json). */
    static float catchValue (float db) noexcept;

    /** A drag's value with the 0 dB catch (Adrian's rig test, 5 Dec: ±0.3 dB
        was too small to feel): crossing 0 dB, the value holds there for
        g7::catchPx screen px of travel. `dragUpPx` is the drag so far (up is
        positive), `pxPerDb` the screen px per dB. */
    static float dragWithCatch (float startDb, float dragUpPx, float pxPerDb) noexcept;

    /** A fader's value from a y in face px (the cap's centre), and back. */
    static float dbForFaceY (float y) noexcept;
    static float faceYForDb (float db) noexcept;

    //==========================================================================
    /** Edits (interactive). A drag or a key moves a fader: onFaderMoved with
        the new value; onFaderDragging (index or -1) while a drag lasts, for
        the curve's readout. */
    std::function<void (int fader, float db)> onFaderMoved;
    std::function<void (int fader)> onFaderDragging;
    std::function<void (bool wide)> onQChanged;
    std::function<void (int input)> onInputChanged;
    std::function<void()> onTreadleToggled;

    /** Right-click on a fader: the app's expression menu, aimed at `target`. */
    std::function<void (int fader, juce::Component& target)> onFaderMenu;

    /** Repaints the parts of the face a fader shows (its column), e.g. while
        the curve's point of that band is dragged. */
    void setHighlightedFader (int index);

    //==========================================================================
    // For tests and the owner's layout.
    juce::Component* getFader (int index) const;
    juce::Component* getQSwitch() const;
    juce::Component* getInputSwitch() const;
    juce::Component* getTreadle() const;

    /** The treadle's angle now (0 at rest, -9 pressed), and whether it moves. */
    float getTreadleAngle() const noexcept;
    bool isTreadleMoving() const noexcept;
    bool isTreadlePressed() const noexcept;

    /** Presses the treadle as a held foot would, and lets go (toggling or
        not, as a release inside or outside it) (tests). */
    void holdTreadleForTests();
    void releaseTreadleForTests (bool toggle);

    /** Moves the treadle's clock (tests; nothing in the app calls it). */
    void advanceTreadleForTests (double ms);

    /** Which frame of the strip an angle shows (frame k is at 1.0 - 0.5 k degrees). */
    static int frameForAngle (float degrees) noexcept;

    /** cubic-bezier(x1, y1, x2, y2) at progress x (CSS timing functions). */
    static float cubicBezier (float x1, float y1, float x2, float y2, float x) noexcept;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Fader;
    class Switch;
    class Treadle;
    friend class Fader;
    friend class Switch;
    friend class Treadle;

    void paintLayer (juce::Graphics&, const juce::String& file, juce::Rectangle<float> faceRect, bool dimmable = true) const;
    void paintFrame (juce::Graphics&) const;
    void paintFocus (juce::Graphics&) const;
    void repaintFace (juce::Rectangle<float> faceRect);

    // The treadle's motion.
    void pressTreadle();
    void releaseTreadle (bool toggle);
    void stepTreadle (double nowMs);
    void startMoving();
    void stopMovingSoon();

    const Mode mode;
    float scale = 1.8f;
    bool tileTreadle = false;
    State state;
    int highlighted = -1;

    std::array<std::unique_ptr<Fader>, numFaders> faders;
    std::unique_ptr<Switch> qSwitch, inputSwitch;
    std::unique_ptr<Treadle> treadle;

    struct Motion
    {
        bool pressed = false;      // the pressed strip (down) or the resting one (up, from release on)
        float fromAngle = 0.0f;    // where this movement started
        double startMs = 0.0;
        float angle = 0.0f;
        bool moving = false;
    } motion;

    juce::VBlankAttachment vblank;   // only while the treadle moves
    double testClockMs = -1.0;       // >= 0: the tests' clock instead of real time
    double nowMs() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalEqFace)
};

} // namespace encore::kit
