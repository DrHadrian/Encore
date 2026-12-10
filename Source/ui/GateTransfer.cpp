// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/GateTransfer.h"

#include "ui/PedalGateStage.h"
#include "ui/theme/EncoreFxTheme.h"

namespace encore
{

namespace gate = theme::fx::gate;

GateTransfer::GateTransfer()
{
    setInterceptsMouseClicks (false, false);
    setAccessible (true);
    setCurve ({});
}

void GateTransfer::setCurve (const Curve& c)
{
    if (c == curve && getTitle().isNotEmpty())
        return;

    curve = c;
    setTitle ("Transfer curve: " + curve.modeName + ", threshold " + PedalGateStage::dbText (curve.thresholdDb)
              + ", range " + PedalGateStage::dbText (curve.rangeDb));
    repaint();
}

void GateTransfer::setRackInset (bool inset)
{
    rackInset = inset;
    repaint();
}

juce::Path GateTransfer::curvePath (const Curve& c, float side)
{
    const auto x = [side] (float db) { return (db + 90.0f) / 90.0f * side; };
    const auto y = [side] (float db) { return side - (juce::jmax (-90.0f, db) + 90.0f) / 90.0f * side; };

    juce::Path p;

    for (int d = -90; d <= 0; ++d)
    {
        const auto out = dsp::steadyOutputDb (c.mode, (float) d, c.thresholdDb, c.rangeDb, c.ratio);

        if (d == -90)
            p.startNewSubPath (x ((float) d), y (out));
        else
            p.lineTo (x ((float) d), y (out));
    }

    return p;
}

void GateTransfer::paint (juce::Graphics& g)
{
    const auto box = getLocalBounds().toFloat();

    if (! rackInset)
    {
        g.setColour (juce::Colour (gate::colour::transferWell));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (juce::Colour (gate::colour::grid));
        g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);
    }

    const auto inner = rackInset ? box : box.reduced (1.0f);
    const auto side = inner.getWidth();
    const auto unit = rackInset ? side / (float) gate::x4TransferSize : 1.0f;   // the inset scales the drawing
    const auto at = juce::AffineTransform::translation (inner.getX(), inner.getY());
    const auto x = [side] (float db) { return (db + 90.0f) / 90.0f * side; };
    const auto y = [side] (float db) { return side - (juce::jmax (-90.0f, db) + 90.0f) / 90.0f * side; };

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (inner.toNearestInt());

    // The 1:1 diagonal, dashed 3 / 3.
    {
        juce::Path diagonal, dashed;
        diagonal.startNewSubPath (0.0f, side);
        diagonal.lineTo (side, 0.0f);
        const float dashes[] = { 3.0f, 3.0f };
        const float scaled[] = { dashes[0] * unit, dashes[1] * unit };
        juce::PathStrokeType (unit).createDashedStroke (dashed, diagonal, scaled, 2);
        g.setColour (juce::Colour (gate::colour::transferDiag));
        g.fillPath (dashed, at);
    }

    // The threshold, amber at 45 %.
    g.setColour (juce::Colour (gate::colour::threshold).withAlpha (0.45f));
    const auto tx = inner.getX() + x (curve.thresholdDb);
    g.drawLine (tx, inner.getY(), tx, inner.getBottom(), unit);

    // The curve.
    g.setColour (juce::Colour (gate::colour::output));
    g.strokePath (curvePath (curve, side), juce::PathStrokeType ((rackInset ? 1.8f : 1.6f) * unit), at);

    // The gate's hysteresis step: where a falling level closes it, dashed 2 / 2 at 45 %.
    if (curve.mode == dsp::GateMode::gate && curve.hysteresisDb > 0.0f)
    {
        const auto from = curve.thresholdDb - curve.hysteresisDb;
        juce::Path step, dashed;
        step.startNewSubPath (x (from), y (from));
        step.lineTo (x (curve.thresholdDb), y (curve.thresholdDb));
        const float dashes[] = { 2.0f, 2.0f };
        const float scaled[] = { dashes[0] * unit, dashes[1] * unit };
        juce::PathStrokeType (unit).createDashedStroke (dashed, step, scaled, 2);
        g.setColour (juce::Colour (gate::colour::output).withAlpha (0.45f));
        g.fillPath (dashed, at);
    }
}

} // namespace encore
