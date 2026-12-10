// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "engine/blocks/GateBlock.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace encore
{

/** One gate's display feed on the message thread (U2, fx-gates-README §4).

    The engine pushes a frame about every 5 ms while its display is active
    (GateBlock::setDisplayActive), and GateBlock::popDisplayFrame has one
    consumer. A gate can be on screen three times at once (the block stage's
    display, the X4's chain tile with its mini history, a second window), so
    the feed is that one consumer: on the 30 Hz timer it pops every waiting
    frame into a 4 s ring, and every view draws from the ring.

    A view holds a Viewer for as long as it shows the gate; the display is
    active while at least one does. With no viewer left the feed goes, and
    the engine stops pushing (it costs nothing). The OPEN LEDs and stomps
    read GateBlock::isOpen() directly and need no feed.

    Message thread only. The ring is made once (800 frames); nothing is
    allocated after that. A Viewer must not outlive its block (the views that
    hold one already hold the block). */
class GateFeed final
{
public:
    using Frame = GateBlock::DisplayFrame;

    static constexpr int ringFrames = 800;   // 4 s of 5 ms frames (theme::fx::gate::historySeconds)

    /** Frames held, oldest first: at (0) is the oldest, at (size() - 1) the newest. */
    int size() const noexcept                { return count; }
    const Frame& at (int fromOldest) const noexcept;
    const Frame& newest() const noexcept     { return at (count - 1); }

    /** Bumped each time frames arrive: a view repaints when it changed. */
    juce::uint32 getGeneration() const noexcept { return generation; }

    /** Pops whatever the engine pushed since the last call (the timer calls it). */
    void pump() noexcept;

    const GateBlock& getBlock() const noexcept { return block; }

    /** A view's hold on its gate's feed (made when the view shows the gate). */
    class Viewer final
    {
    public:
        explicit Viewer (GateBlock&);
        ~Viewer();

        const GateFeed& feed() const noexcept { return *shared; }

    private:
        GateFeed* shared;
        JUCE_DECLARE_NON_COPYABLE (Viewer)
    };

    /** Every feed's frames, now (tests; the timer does it 30 times a second). */
    static void pumpAll();

    /** How many feeds exist (tests: none once no view shows a gate). */
    static int numFeeds();

    /** Feeds that outlived their gate (the chain freed before the views let go of
        it): a fault in the order of the UI's timer, which this counts and survives
        instead of touching the freed gate. Tests: must stay 0 (AUDIT-U2 item 1). */
    static int numOutlivedGates() noexcept;

    explicit GateFeed (GateBlock&);
    ~GateFeed();

private:
    GateBlock& block;
    juce::WeakReference<Block> blockAlive;   // cleared when the gate is freed (message thread)
    std::vector<Frame> ring;
    int start = 0, count = 0, viewers = 0;
    juce::uint32 generation = 0;

    JUCE_DECLARE_NON_COPYABLE (GateFeed)
};

} // namespace encore
