// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/StudioGateTile.h"

#include "ui/kit/FxArt.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Paint.h"

namespace encore
{

namespace
{
    // Board RackTile, in its 117 x 65 px (scaled to the tile).
    constexpr float boardW = 117.0f, boardH = 65.0f;
    const juce::Rectangle<float> screen { 7.0f, 13.0f, 103.0f, 33.0f };
    constexpr float ledW = 9.0f, ledH = 5.0f, ledDot = 2.5f, ledY = 5.0f, ledRight = 7.0f, ledGap = 3.0f;
}

StudioGateTile::StudioGateTile (StudioGateBlock& b) : block (b), viewer (b)
{
    setInterceptsMouseClicks (false, false);   // the tile owns the click
    setSize (width, height);
}

float StudioGateTile::thresholdDb() const
{
    auto& b = const_cast<StudioGateBlock&> (block);
    const auto smart = juce::roundToInt (b.findParameter ("mode")->getValue()) == (int) StudioGateBlock::Mode::smart;
    return smart ? block.getLearnedFloorDb() + b.findParameter ("smartOffset")->getValue() : b.findParameter ("threshold")->getValue();
}

void StudioGateTile::refresh()
{
    const auto generation = viewer.feed().getGeneration();
    const auto open = block.isEnabled() && block.isOpen();
    const auto on = block.isEnabled();
    const auto threshold = thresholdDb();

    if (generation != shownGeneration || open != shownOpen || on != shownOn || ! juce::approximatelyEqual (threshold, shownThreshold))
    {
        shownGeneration = generation;
        shownOpen = open;
        shownOn = on;
        shownThreshold = threshold;
        repaint();
    }
}

void StudioGateTile::paint (juce::Graphics& g)
{
    const auto scale = (float) getWidth() / boardW;
    const auto on = block.isEnabled();
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (on ? kit::fxArt::get ("x4/x4_tile.png") : kit::fxArt::off ("x4/x4_tile.png"), getLocalBounds().toFloat());

    g.addTransform (juce::AffineTransform::scale (scale));

    // The wordmark and X4 (live print), dimmed with the art when off.
    const auto print = on ? 1.0f : theme::fx::colour::offBrightness;
    theme::drawLogo (g, { 7.0f, 5.0f, 29.0f, 5.0f }, juce::Colour (0xffE6E7EA).withMultipliedBrightness (print),
                     juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid);
    theme::paint::text (g, "X4", { 39.0f, 4.0f, 20.0f, 7.0f }, { 4.5f, theme::type::Weight::extraBold, 0.14f, true },
                        juce::Colour (0xffC9CBCF).withMultipliedBrightness (print).getARGB());

    // ON (red), and before it OPEN (amber), with their glow when lit.
    const auto led = [&g] (float x, juce::uint32 lit, juce::uint32 dark, bool isLit)
    {
        const auto dot = juce::Rectangle<float> (ledDot, ledDot).withCentre ({ x + ledW * 0.5f, ledY + ledH * 0.5f });

        if (isLit)
        {
            juce::Path p;
            p.addEllipse (dot);
            juce::DropShadow (juce::Colour (lit), 3, {}).drawForPath (g, p);
        }

        g.setColour (juce::Colour (isLit ? lit : dark));
        g.fillEllipse (dot);
    };

    const auto onX = boardW - ledRight - ledW;
    led (onX, 0xffFF3B30, 0xff3A1C1A, on);
    led (onX - ledGap - ledW, 0xffFFB340, 0xff3A3022, on && block.isOpen());

    // The mini history: 4 s of the feed, 0 dB at the top to -90 at the bottom.
    const auto& feed = viewer.feed();
    const auto n = feed.size();
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (screen.toNearestInt());

    if (! on)
        g.beginTransparencyLayer (theme::fx::colour::offBrightness);

    const auto yFor = [] (float db) { return screen.getY() + juce::jlimit (0.0f, screen.getHeight(), -db / 90.0f * screen.getHeight()); };

    if (n > 1)
    {
        const auto xFor = [n] (int i) { return screen.getX() + (float) (i + GateFeed::ringFrames - n) * screen.getWidth() / (float) (GateFeed::ringFrames - 1); };

        // Where it turns down more than 3 dB: shaded.
        g.setColour (juce::Colours::black.withAlpha (0.5f));

        for (int i = 0; i < n; ++i)
            if (feed.at (i).reductionDb > 3.0f)
                g.fillRect (juce::Rectangle<float> (xFor (i), screen.getY(), juce::jmax (0.4f, screen.getWidth() / (float) GateFeed::ringFrames + 0.05f), screen.getHeight()));

        juce::Path input, output;
        input.startNewSubPath (xFor (0), screen.getBottom());

        for (int i = 0; i < n; ++i)
        {
            const auto& f = feed.at (i);
            input.lineTo (xFor (i), yFor (f.inputDb));

            if (i == 0)
                output.startNewSubPath (xFor (i), yFor (f.outputDb));
            else
                output.lineTo (xFor (i), yFor (f.outputDb));
        }

        input.lineTo (xFor (n - 1), screen.getBottom());
        input.closeSubPath();
        g.setColour (juce::Colour (0x33C7CACD));
        g.fillPath (input);
        g.setColour (juce::Colour (0xffF2F2F4));
        g.strokePath (output, juce::PathStrokeType (0.9f));
    }

    // The threshold, amber dashed 2 / 1.5.
    juce::Path line, dashed;
    const auto ty = yFor (thresholdDb());
    line.startNewSubPath (screen.getX(), ty);
    line.lineTo (screen.getRight(), ty);
    const float dashes[] { 2.0f, 1.5f };
    juce::PathStrokeType (0.7f).createDashedStroke (dashed, line, dashes, 2);
    g.setColour (juce::Colour (theme::fx::gate::colour::threshold));
    g.fillPath (dashed);

    if (! on)
        g.endTransparencyLayer();
}

} // namespace encore
