// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "engine/blocks/StudioGateBlock.h"
#include "ui/GateFeed.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore
{

/** The X4 in the chain (RackTile model x4, fx-x4-tile-*): x4_tile.png at 151 x 84 (the
    board's 117 x 65 scaled), the wordmark and X4, the OPEN (amber) and ON (red) LEDs, and
    the live mini history from the gate's feed (input fill, output, the shading where it
    turns down more than 3 dB, the threshold amber dashed). Off: the art's off look, the
    LEDs dark. Static: the tile owns the click, the gear has no tooltip. Message thread. */
class StudioGateTile final : public juce::Component
{
public:
    explicit StudioGateTile (StudioGateBlock&);

    static constexpr int width = 151, height = 84;

    /** From the chain strip's timer: repaints when the feed, OPEN or ON changed. */
    void refresh();

    /** The threshold the mini history draws, dB (Smart: the floor plus the offset). */
    float thresholdDb() const;

    void paint (juce::Graphics&) override;

private:
    StudioGateBlock& block;
    GateFeed::Viewer viewer;
    juce::uint32 shownGeneration = 0;
    bool shownOpen = false, shownOn = true;
    float shownThreshold = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioGateTile)
};

} // namespace encore
