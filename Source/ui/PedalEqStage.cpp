// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/PedalEqStage.h"

#include "ui/PedalEqCurveData.h"
#include "ui/theme/EncoreFxTheme.h"

namespace encore
{

namespace g7 = theme::fx::g7;

namespace
{
    constexpr int padTop = 6, padX = 12, padBottom = 14;   // the block stage's padding (as the amp)
    constexpr int curvePoints = 600;                        // one per px of the well
}

juce::String PedalEqStage::paramIdFor (int fader)
{
    return fader < PedalEqBlock::numBands ? juce::String (PedalEqBlock::bandIds[(size_t) fader]) : juce::String ("level");
}

PedalEqStage::PedalEqStage (PedalEqBlock& b) : block (b)
{
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (curve);
    addAndMakeVisible (face);

    face.onFaderMoved = [this] (int fader, float db) { setParameter (paramIdFor (fader), db); };
    face.onFaderDragging = [this] (int fader)
    {
        draggedFader = fader;
        curve.setReadoutFor (fader < PedalEqBlock::numBands ? fader : -1);   // Level has no point of its own
    };
    face.onQChanged = [this] (bool wide) { setParameter ("qMode", wide ? 1.0f : 0.0f); };
    face.onInputChanged = [this] (int input) { setParameter ("input", (float) input); };
    face.onTreadleToggled = [this]
    {
        block.setEnabled (! block.isEnabled());
        refresh();

        if (onPowerToggled != nullptr)
            onPowerToggled();

        if (onEdited != nullptr)
            onEdited();
    };
    face.onFaderMenu = [this] (int fader, juce::Component& target)
    {
        if (onExpressionMenu != nullptr)
            onExpressionMenu (paramIdFor (fader), target);
    };

    curve.onPointMoved = [this] (int band, float db) { setParameter (paramIdFor (band), db); };
    curve.onPointDragging = [this] (int band)
    {
        draggedPoint = band;
        face.setHighlightedFader (band);
    };
    curve.onPointMenu = [this] (int band, juce::Component& target)
    {
        if (onExpressionMenu != nullptr)
            onExpressionMenu (paramIdFor (band), target);
    };

    refresh();
}

PedalEqStage::~PedalEqStage() = default;

void PedalEqStage::setCurveShown (bool shouldShow)
{
    if (curveShown != shouldShow)
    {
        curveShown = shouldShow;
        curve.setVisible (curveShown);
        resized();
    }
}

float PedalEqStage::getFaceScale() const noexcept
{
    return face.getScale();
}

void PedalEqStage::setParameter (const juce::String& id, float value)
{
    if (auto* p = block.findParameter (id))
    {
        p->setValue (value);
        refresh();

        if (onEdited != nullptr)
            onEdited();
    }
}

void PedalEqStage::resized()
{
    // README §4: scale = min (1.8, (content height - 20 - 116 when the curve shows) / 210).
    const auto area = getLocalBounds().withTrimmedTop (padTop).withTrimmedBottom (padBottom).reduced (padX, 0);
    const auto curveBlock = curveShown ? g7::curveH + g7::curveGap : 0;
    const auto fit = ((float) getHeight() - (float) (padTop + padBottom) - (float) curveBlock) / g7::faceH;
    const auto byWidth = (float) area.getWidth() / g7::faceW;
    const auto scale = juce::jmax (0.2f, juce::jmin (g7::stageScale, fit, byWidth));

    if (! juce::approximatelyEqual (scale, face.getScale()))
        face.setScale (scale);

    // The face box stands on the stage's bottom, centred; its shadow hangs round it.
    const auto margin = kit::PedalEqFace::marginFor (scale);
    const auto faceW = juce::roundToInt (g7::faceW * scale), faceH = juce::roundToInt (g7::faceH * scale);
    const auto faceLeft = area.getX() + (area.getWidth() - faceW) / 2;
    const auto faceTop = area.getBottom() - faceH;
    face.setTopLeftPosition (faceLeft - (int) margin, faceTop - (int) margin);

    if (curveShown)
    {
        const auto w = juce::jmin (g7::curveW, area.getWidth());
        // The 12 px are from the well's 1 px border, which sits round the 600 x 104 (fx-g7-on: well 269-375, face 387).
        curve.setBounds (area.getX() + (area.getWidth() - w) / 2, faceTop - g7::curveGap - 1 - g7::curveH, w, g7::curveH);
    }
}

void PedalEqStage::refresh()
{
    // The face: values, the pedals that move them, Q, Input, on, HOT.
    kit::PedalEqFace::State s;

    for (int i = 0; i < kit::PedalEqFace::numFaders; ++i)
    {
        const auto id = paramIdFor (i);

        if (const auto* p = block.findParameter (id))
            s.db[(size_t) i] = p->getValue();

        s.pedal[(size_t) i] = getExpressionPedal != nullptr ? getExpressionPedal (id) : 0;
    }

    const auto* q = block.findParameter ("qMode");
    const auto* input = block.findParameter ("input");
    s.wide = q != nullptr && q->getValue() >= 0.5f;
    s.input = input != nullptr ? juce::roundToInt (input->getValue()) : 1;
    s.on = block.isEnabled();
    s.hot = block.isEnabled() && block.isHot();

    // A fader being dragged keeps the value under the finger.
    if (draggedFader >= 0)
        s.db[(size_t) draggedFader] = face.getState().db[(size_t) draggedFader];

    face.setState (s);

    // The curve: rebuilt only when what it draws from changed.
    std::vector<float> values (s.db.begin(), s.db.end());
    values.push_back (s.wide ? 1.0f : 0.0f);
    values.push_back ((float) s.input);

    for (auto pedal : s.pedal)
        values.push_back ((float) pedal);

    values.push_back ((float) block.getPreparedSpec().sampleRate);

    if (values != shownValues)
    {
        shownValues = values;
        curve.setResponse (pedalEqCurve::response (block, curvePoints));
        curve.setPoints (pedalEqCurve::points (block, getExpressionPedal));
    }

    curve.setOn (block.isEnabled());
}

} // namespace encore
