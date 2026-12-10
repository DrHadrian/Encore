// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "ui/GateFeed.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <optional>
#include <vector>

namespace encore
{

/** The gate display (fx-gates-README §4; DESIGN-SYSTEM, Gates): the last 4 s
    of a gate's feed, 0 dB at the top and -90 dB at the bottom, grid at -24 /
    -48 / -72. Input grey with its fill, output white, the key blue (only when
    it isn't the gate's own input); spans turned down more than 3 dB shaded;
    the threshold amber dashed, the close line amber dotted, the learned floor
    blue dotted; a chip (Learning frozen, Listening, the key's info) and a
    readout while something is dragged.

    Two styles, as the boards draw them:
    - pedal (the S2, above the pedal, 600 x 112): the open strip along the
      bottom, a gain reduction meter on the right, labels right 26;
    - studio (the X4's well, any size): the gain reduction hanging red from
      the top, the close line, labels right 8; the threshold line can be
      dragged, and takes the keys after a click (kit::clickFocus): up / down
      0.5 dB, Shift 0.1, Esc hands them back;
    - rack (the X4 rack's screen, X4Rack): as studio, without the legend, the
      dB scale on the right edge, the labels 52 px in, chips at 30 px down
      (beside the transfer inset when it shows: setChipLeft), the line caught
      within 14 px.

    It holds a GateFeed::Viewer for its gate while it shows one (setGate),
    so the engine pushes frames only while a display is on screen; it draws
    the feed's ring, and repaints when the feed has new frames (refresh, on
    the owner's 30 Hz timer). Message thread only. */
class GateDisplay final : public juce::Component,
                          public juce::SettableTooltipClient
{
public:
    enum class Style { pedal, studio, rack };
    using Frame = GateFeed::Frame;

    explicit GateDisplay (Style);
    ~GateDisplay() override;

    /** The gate to draw (nullptr: none). Takes a Viewer on its feed while set. */
    void setGate (GateBlock*);

    /** Draws these frames instead of a feed (tests, a recorded feed). */
    void setFramesForTests (std::vector<Frame>);

    /** What the lines and labels say; the owner works them out from the block. */
    struct Lines
    {
        float thresholdDb = -60.0f;
        juce::String thresholdText;              // "Threshold −66 dB · 12 dB above the noise floor"
        std::optional<float> closeDb;            // studio: the close line (threshold - hysteresis)
        juce::String closeText;                  // "Closes below −66 dB"
        std::optional<float> floorDb;            // the learned floor (S2, X4 Smart)
        juce::String floorText;                  // "Noise floor −78 dB · learned"
        bool showKey = false;                    // the key trace (only when the key isn't its own input)

        bool operator== (const Lines&) const = default;
    };

    void setLines (const Lines&);
    const Lines& getLines() const noexcept { return lines; }

    /** A chip at the top left ("Learning frozen · tuner open", "Listening to
        the key · Guitar", a key's info in amber); empty text: none. */
    void setChip (const juce::String& text, bool amber, const juce::String& tooltip = {});

    /** Where the chip and readout start from the left (-1: the style's own). */
    void setChipLeft (float left);

    /** The readout while a control is turned ("Threshold 5.5 · −62 dB, ..."); empty: none. */
    void setReadout (const juce::String&);

    /** Off: the display at 45 %. */
    void setOn (bool);

    /** Repaints if the feed has new frames (the owner's 30 Hz timer). */
    void refresh();

    /** The studio style's threshold line: dragged or turned by keys. */
    std::function<void (float db)> onThresholdChanged;
    std::function<void (bool active)> onThresholdDragging;   // the readout's owner
    juce::Component* getThresholdLine() const noexcept;

    /** dB to y in this component (0 at the top, -90 at the bottom), and back. */
    float yForDb (float db) const noexcept;
    float dbForY (float y) const noexcept;

    /** Frames drawn now (the feed's or the test's). */
    int numFrames() const noexcept;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class ThresholdLine;

    Frame frameAt (int index) const noexcept;
    void paintContent (juce::Graphics&);
    void paintHistory (juce::Graphics&, juce::Rectangle<float> area) const;
    void paintLabels (juce::Graphics&, juce::Rectangle<float> area) const;

    const Style style;
    std::unique_ptr<GateFeed::Viewer> viewer;
    GateBlock* gate = nullptr;
    std::vector<Frame> testFrames;
    bool useTestFrames = false;
    juce::uint32 shownGeneration = 0;

    Lines lines;
    juce::String chipText, readout;
    bool chipAmber = false;
    float chipLeft = -1.0f;
    bool on = true;

    std::unique_ptr<ThresholdLine> thresholdLine;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GateDisplay)
};

} // namespace encore
