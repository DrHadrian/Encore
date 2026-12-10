// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/GateDisplay.h"

#include "ui/kit/Chip.h"
#include "ui/kit/ClickFocus.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreTheme.h"
#include "ui/theme/Paint.h"

namespace encore
{

namespace gate = theme::fx::gate;

namespace
{
    constexpr float reducedDb = 3.0f;   // turned down more than this: shaded (and, on the S2, not "open")

    // What the boards draw (S2Edit, X4Edit), where it differs between the styles.
    struct Look
    {
        float shadeAlpha, inputFillAlpha, outputWidth, thresholdWidth, dashOn, dashOff;
        float gridLabelX, gridLabelUp, gridLabelPx;
        float legendX, legendY, legendPx, legendPad;
        float labelRight, labelPx;
        float chipX, chipY, readoutX, readoutY;
    };

    constexpr Look pedalLook  { 0.45f, 0.16f, 1.5f, 1.4f, 6.0f, 4.0f, 5.0f, 11.0f, 9.0f,  6.0f, 4.0f, 9.5f, 3.0f, 26.0f, 9.5f,  6.0f, 22.0f, 8.0f, 20.0f };
    constexpr Look studioLook { 0.42f, 0.15f, 1.6f, 1.6f, 7.0f, 5.0f, 6.0f, 12.0f, 9.5f,  8.0f, 5.0f, 10.0f, 4.0f, 8.0f, 10.0f,  8.0f, 24.0f, 8.0f, 24.0f };
    // The rack's screen (X4Rack): no legend, the scale on the right edge, labels 52 px in, chips at 30.
    constexpr Look rackLook   { 0.42f, 0.15f, 1.6f, 1.6f, 7.0f, 5.0f, 6.0f, 13.0f, 9.5f,  0.0f, 0.0f, 10.0f, 0.0f, 52.0f, 10.0f,  8.0f, 30.0f, 8.0f, 30.0f };

    const Look& lookFor (GateDisplay::Style s)
    {
        return s == GateDisplay::Style::pedal ? pedalLook : s == GateDisplay::Style::rack ? rackLook : studioLook;
    }

    bool isStudioLike (GateDisplay::Style s) { return s != GateDisplay::Style::pedal; }

    juce::Font numFont (float px)
    {
        return theme::font ({ px, theme::type::Weight::regular, 0.0f, false, true });   // tabular numbers ("num")
    }

    float lineHeight (float px) { return std::round (px * 1.16f); }

    const juce::String& minus()
    {
        static const juce::String text (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
        return text;
    }

    juce::String dbLabel (float db)   // "−24 dB"
    {
        return juce::String (juce::roundToInt (db)).replace ("-", minus()) + " dB";
    }

    void dashedLine (juce::Graphics& g, float x0, float x1, float y, float width, float on, float off)
    {
        juce::Path line;
        line.startNewSubPath (x0, y);
        line.lineTo (x1, y);
        juce::Path dashed;
        const float dashes[] { on, off };
        juce::PathStrokeType (width).createDashedStroke (dashed, line, dashes, 2);
        g.fillPath (dashed);
    }

    /** A label with the display's dark backing (#0E0E10 at 85 %; the rack's screen #08090A), its right edge at `right`. */
    void backedText (juce::Graphics& g, const juce::String& text, float right, float top, float px, float pad, juce::Colour ink,
                     juce::uint32 backing = gate::colour::legendFill)
    {
        const auto font = numFont (px);
        const auto w = theme::textWidth (font, text) + 2.0f * pad;
        const auto box = juce::Rectangle<float> (right - w, top, w, lineHeight (px));
        g.setColour (juce::Colour (backing));
        g.fillRect (box);
        g.setColour (ink);
        g.setFont (font);
        g.drawText (text, box.reduced (pad, 0.0f), juce::Justification::centredLeft, false);
    }
}

static juce::Rectangle<float> historyArea (const juce::Component& c, GateDisplay::Style style)
{
    // The S2's well has a 1 px border round its 600 x 112; the X4's well is its owner's.
    return style == GateDisplay::Style::pedal ? c.getLocalBounds().toFloat().reduced (1.0f) : c.getLocalBounds().toFloat();
}

//==============================================================================
/** The studio style's threshold line: a band round the line that drags it,
    and takes the keys after a click. Paints nothing (the display does). */
class GateDisplay::ThresholdLine final : public juce::Component,
                                         public juce::SettableTooltipClient
{
public:
    explicit ThresholdLine (GateDisplay& d) : display (d)
    {
        kit::clickFocus::allow (*this);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setTitle ("Threshold line");
        setTooltip ("Drag the threshold line up or down");
    }

    ~ThresholdLine() override { kit::clickFocus::releaseWhileGoing (*this); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;

        kit::clickFocus::take (*this);
        dragging = true;
        startDb = display.lines.thresholdDb;   // the line follows the pointer from where it was caught

        if (display.onThresholdDragging != nullptr)
            display.onThresholdDragging (true);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging)
            set (startDb - (float) e.getDistanceFromDragStartY() / juce::jmax (1.0f, historyArea (display, display.style).getHeight()) * -gate::dbBottom);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! dragging)
            return;

        dragging = false;

        if (display.onThresholdDragging != nullptr)
            display.onThresholdDragging (false);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto step = key.getModifiers().isShiftDown() ? 0.1f : 0.5f;
        const auto db = display.lines.thresholdDb;

        if (key.isKeyCode (juce::KeyPress::upKey))        set (db + step);
        else if (key.isKeyCode (juce::KeyPress::downKey)) set (db - step);
        else if (key.isKeyCode (juce::KeyPress::escapeKey) && kit::clickFocus::holder() == this) kit::clickFocus::release (*this);
        else return false;

        return true;
    }

    void focusGained (FocusChangeType) override { kit::clickFocus::arrived (*this); display.repaint(); }
    void focusLost (FocusChangeType) override   { display.repaint(); }

private:
    void set (float db)
    {
        const auto value = juce::jlimit (-90.0f, 0.0f, std::round (db * 10.0f) / 10.0f);

        if (juce::approximatelyEqual (value, display.lines.thresholdDb))
            return;

        auto l = display.lines;
        l.thresholdDb = value;
        display.setLines (l);

        if (display.onThresholdChanged != nullptr)
            display.onThresholdChanged (value);
    }

    GateDisplay& display;
    bool dragging = false;
    float startDb = 0.0f;
};

//==============================================================================
GateDisplay::GateDisplay (Style s) : style (s)
{
    setOpaque (false);
    setTitle ("Gate display");

    if (isStudioLike (style))
    {
        thresholdLine = std::make_unique<ThresholdLine> (*this);
        addAndMakeVisible (*thresholdLine);
    }
    else
    {
        setSize (gate::s2DisplayW + 2, gate::s2DisplayH + 2);   // the well and its 1 px border
    }
}

GateDisplay::~GateDisplay() = default;

void GateDisplay::setGate (GateBlock* newGate)
{
    if (newGate == gate)
        return;

    viewer.reset();
    gate = newGate;

    if (gate != nullptr)
        viewer = std::make_unique<GateFeed::Viewer> (*gate);

    shownGeneration = 0;
    repaint();
}

void GateDisplay::setFramesForTests (std::vector<Frame> frames)
{
    testFrames = std::move (frames);
    useTestFrames = true;
    repaint();
}

void GateDisplay::setLines (const Lines& l)
{
    if (l == lines)
        return;

    lines = l;
    resized();
    repaint();
}

void GateDisplay::setChip (const juce::String& text, bool amber, const juce::String& tooltip)
{
    if (text == chipText && amber == chipAmber)
        return;

    chipText = text;
    chipAmber = amber;
    setTooltip (tooltip);
    repaint();
}

void GateDisplay::setChipLeft (float left)
{
    if (! juce::approximatelyEqual (left, chipLeft))
    {
        chipLeft = left;
        repaint();
    }
}

void GateDisplay::setReadout (const juce::String& text)
{
    if (text != readout)
    {
        readout = text;
        repaint();
    }
}

void GateDisplay::setOn (bool shouldBeOn)
{
    if (shouldBeOn != on)
    {
        on = shouldBeOn;
        repaint();
    }
}

void GateDisplay::refresh()
{
    if (viewer != nullptr && viewer->feed().getGeneration() != shownGeneration)
    {
        shownGeneration = viewer->feed().getGeneration();
        repaint();
    }
}

juce::Component* GateDisplay::getThresholdLine() const noexcept { return thresholdLine.get(); }

int GateDisplay::numFrames() const noexcept
{
    if (useTestFrames)
        return (int) testFrames.size();

    return viewer != nullptr ? viewer->feed().size() : 0;
}

GateDisplay::Frame GateDisplay::frameAt (int index) const noexcept
{
    if (useTestFrames)
        return juce::isPositiveAndBelow (index, (int) testFrames.size()) ? testFrames[(size_t) index] : Frame {};

    return viewer != nullptr ? viewer->feed().at (index) : Frame {};
}

float GateDisplay::yForDb (float db) const noexcept
{
    const auto area = historyArea (*this, style);
    return area.getY() + juce::jlimit (0.0f, area.getHeight(), -db / -gate::dbBottom * area.getHeight());
}

float GateDisplay::dbForY (float y) const noexcept
{
    const auto area = historyArea (*this, style);
    return juce::jlimit (gate::dbBottom, 0.0f, -(y - area.getY()) / area.getHeight() * -gate::dbBottom);
}

void GateDisplay::resized()
{
    if (thresholdLine != nullptr)
    {
        const auto band = style == Style::rack ? 28 : 12;   // a band round the line catches it (the rack's: within 14 px)
        const auto y = juce::roundToInt (yForDb (lines.thresholdDb));
        thresholdLine->setBounds (0, y - band / 2, getWidth(), band);
    }
}

void GateDisplay::paintHistory (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto& look = lookFor (style);
    const auto n = numFrames();
    const auto x0 = area.getX(), w = area.getWidth();
    const auto xAt = [&] (int i) { return x0 + (n > 1 ? (float) i * w / (float) (n - 1) : 0.0f); };

    // The grid.
    g.setColour (juce::Colour (gate::colour::grid));

    for (const auto db : { -24.0f, -48.0f, -72.0f })
        g.fillRect (area.getX(), yForDb (db) - 0.5f, w, 1.0f);

    if (n < 2)
        return;

    // Turned down more than 3 dB: shaded.
    g.setColour (juce::Colours::black.withAlpha (look.shadeAlpha));

    for (int i = 0, start = -1; i <= n; ++i)
    {
        const auto shaded = i < n && frameAt (i).reductionDb > reducedDb;

        if (shaded && start < 0)
            start = i;

        if (! shaded && start >= 0)
        {
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xAt (start), area.getY(), juce::jmax (xAt (start) + 1.0f, xAt (i)), area.getBottom()));
            start = -1;
        }
    }

    juce::Path input, output, key, reduction;

    for (int i = 0; i < n; ++i)
    {
        const auto f = frameAt (i);
        const juce::Point<float> in { xAt (i), yForDb (f.inputDb) }, out { xAt (i), yForDb (juce::jmax (gate::dbBottom, f.outputDb)) };
        const juce::Point<float> k { xAt (i), yForDb (f.keyDb) };
        const juce::Point<float> gr { xAt (i), yForDb (-0.5f * f.reductionDb) };   // the board hangs it at half scale from the top

        if (i == 0) { input.startNewSubPath (in); output.startNewSubPath (out); key.startNewSubPath (k); reduction.startNewSubPath (x0, area.getY()); }
        else        { input.lineTo (in); output.lineTo (out); key.lineTo (k); }

        reduction.lineTo (gr);
    }

    // The gain reduction hanging red from the top (fill at 20 %, edge at 75 %): the rack's screen draws
    // it under the input, the well over everything (as the boards do).
    const auto paintReduction = [&]
    {
        reduction.lineTo (area.getRight(), area.getY());
        reduction.closeSubPath();
        g.setColour (juce::Colour (gate::colour::gainReduction).withAlpha (0.2f));
        g.fillPath (reduction);
        g.setColour (juce::Colour (gate::colour::gainReduction).withAlpha (0.75f));
        g.strokePath (reduction, juce::PathStrokeType (1.0f));
    };

    if (style == Style::rack)
        paintReduction();

    juce::Path fill (input);
    fill.lineTo (area.getRight(), area.getBottom());
    fill.lineTo (x0, area.getBottom());
    fill.closeSubPath();
    g.setColour (juce::Colour (0xffC7CACD).withAlpha (look.inputFillAlpha));
    g.fillPath (fill);
    g.setColour (juce::Colour (gate::colour::input));
    g.strokePath (input, juce::PathStrokeType (1.0f));

    if (isStudioLike (style) && lines.showKey)
    {
        g.setColour (juce::Colour (gate::colour::key));
        g.strokePath (key, juce::PathStrokeType (1.2f));
    }

    g.setColour (juce::Colour (gate::colour::output));
    g.strokePath (output, juce::PathStrokeType (look.outputWidth));

    if (style == Style::studio)
        paintReduction();
}

void GateDisplay::paintLabels (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto& look = lookFor (style);
    const auto h = area.getHeight();

    // The grid's labels (the rack's screen: on its right edge, #8C8C93).
    g.setFont (numFont (look.gridLabelPx));
    g.setColour (juce::Colour (style == Style::rack ? 0xff8C8C93 : gate::colour::scaleLabel));

    for (const auto db : { -24.0f, -48.0f, -72.0f })
    {
        if (style == Style::rack)
            g.drawText (dbLabel (db), juce::Rectangle<float> (area.getRight() - 6.0f - 60.0f, yForDb (db) - look.gridLabelUp, 60.0f, lineHeight (look.gridLabelPx)),
                        juce::Justification::centredRight, false);
        else
            g.drawText (dbLabel (db), juce::Rectangle<float> (area.getX() + look.gridLabelX, yForDb (db) - look.gridLabelUp, 60.0f, lineHeight (look.gridLabelPx)),
                        juce::Justification::centredLeft, false);
    }

    // The legend: "last 4 s · input grey · ...", the colour words in their colours (not on the rack's screen).
    if (style != Style::rack)
    {
        struct Part { juce::String text; juce::uint32 colour; };
        std::vector<Part> parts;
        const juce::uint32 base = 0xff8C8C93;
        const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));

        if (style == Style::pedal)
            parts = { { "last 4 s" + dot + "input ", base }, { "grey", 0xffC4C4C9 }, { dot + "output ", base }, { "white", 0xffF2F2F4 },
                      { dot + "open ", base }, { "amber strip", 0xffFFB340 }, { dot + "gain reduction ", base }, { "red bar", 0xffD9685E } };
        else
        {
            parts = { { "last 4 s" + dot + "input ", base }, { "grey", 0xffC4C4C9 } };

            if (lines.showKey)
                parts.insert (parts.end(), { { dot + "key ", base }, { "blue", gate::colour::key } });

            parts.insert (parts.end(), { { dot + "output ", base }, { "white", 0xffF2F2F4 }, { dot + "gain reduction ", base },
                                         { "red", 0xffD9685E }, { " (from the top)", base } });
        }

        const auto font = numFont (look.legendPx);
        float width = 0.0f;

        for (const auto& p : parts)
            width += theme::textWidth (font, p.text);

        const auto box = juce::Rectangle<float> (area.getX() + look.legendX, area.getY() + look.legendY, width + 2.0f * look.legendPad, lineHeight (look.legendPx));
        g.setColour (juce::Colour (gate::colour::legendFill));
        g.fillRoundedRectangle (box, 2.0f);
        g.setFont (font);
        auto x = box.getX() + look.legendPad;

        for (const auto& p : parts)
        {
            const auto pw = theme::textWidth (font, p.text);
            g.setColour (juce::Colour (p.colour));
            g.drawText (p.text, juce::Rectangle<float> (x, box.getY(), pw + 2.0f, box.getHeight()), juce::Justification::centredLeft, false);
            x += pw;
        }
    }

    // The threshold's, the close line's and the floor's labels.
    const auto right = area.getRight() - look.labelRight;
    const auto backing = style == Style::rack ? 0xD908090Au : gate::colour::legendFill;
    const auto thresholdY = yForDb (lines.thresholdDb) - area.getY();

    if (lines.thresholdText.isNotEmpty())
    {
        const auto top = style == Style::pedal ? juce::jmax (2.0f, thresholdY - 14.0f)
                       : style == Style::rack ? juce::jmax (28.0f, std::round (thresholdY - 16.0f))
                                              : juce::jmax (0.18f * h, thresholdY - 0.07f * h);
        backedText (g, lines.thresholdText, right, area.getY() + top, look.labelPx, 3.0f, juce::Colour (gate::colour::threshold), backing);
    }

    if (isStudioLike (style) && lines.closeDb.has_value() && lines.closeText.isNotEmpty())
    {
        const auto closeY = yForDb (*lines.closeDb) - area.getY();
        const auto top = style == Style::rack ? juce::jmin (h - 18.0f, std::round (closeY + 2.0f)) : juce::jmin (0.92f * h, closeY + 0.01f * h);
        backedText (g, lines.closeText, right, area.getY() + top, look.labelPx, 3.0f, juce::Colour (gate::colour::threshold).withAlpha (0.75f), backing);
    }

    if (style == Style::pedal && lines.floorDb.has_value() && lines.floorText.isNotEmpty())
    {
        const auto top = juce::jmin (h - 26.0f, yForDb (*lines.floorDb) - area.getY() + 2.0f);
        backedText (g, lines.floorText, right, area.getY() + top, look.labelPx, 3.0f, juce::Colour (gate::colour::floor));
    }

    // A chip, or the readout over it while something turns.
    if (readout.isNotEmpty())
    {
        const auto font = numFont (10.5f);
        const auto box = juce::Rectangle<float> (area.getX() + (chipLeft >= 0.0f ? chipLeft : look.readoutX), area.getY() + look.readoutY,
                                                 theme::textWidth (font, readout) + 14.0f, lineHeight (10.5f) + 6.0f);
        g.setColour (juce::Colour (0xfa232327));
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (juce::Colour (0xff3A3A3F));
        g.drawRoundedRectangle (box.reduced (0.5f), 4.5f, 1.0f);
        g.setColour (juce::Colour (0xffF2F2F4));
        g.setFont (font);
        g.drawText (readout, box.reduced (7.0f, 0.0f), juce::Justification::centredLeft, false);
    }
    else if (chipText.isNotEmpty())
    {
        const auto box = juce::Rectangle<float> (area.getX() + (chipLeft >= 0.0f ? chipLeft : look.chipX), area.getY() + look.chipY, kit::chipWidth (chipText), 16.0f);
        kit::paintChip (g, box, chipText, chipAmber ? kit::ChipStyle::amber : kit::ChipStyle::exp);
    }
}

void GateDisplay::paint (juce::Graphics& g)
{
    if (! on)
    {
        // Off: the whole display at 45 % (drawn once into an image, then laid down faded).
        const auto scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
        juce::Image layer (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)),
                           juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
        {
            juce::Graphics lg (layer);
            lg.addTransform (juce::AffineTransform::scale (scale));
            paintContent (lg);
        }
        g.setOpacity (0.45f);
        g.drawImage (layer, getLocalBounds().toFloat());
        return;
    }

    paintContent (g);
}

void GateDisplay::paintContent (juce::Graphics& g)
{
    const auto area = historyArea (*this, style);

    if (style == Style::pedal)
        theme::paint::inset (g, getLocalBounds().toFloat(), 0xff0E0E10, 0xff050506, 6.0f, 0xb3000000);

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (area.toNearestInt());

        paintHistory (g, area);

        // The lines: the learned floor (blue dotted), the threshold (amber dashed), the close line (amber dotted, 50 %).
        const auto& look = lookFor (style);

        if (lines.floorDb.has_value())
        {
            g.setColour (juce::Colour (gate::colour::floor));
            dashedLine (g, area.getX(), area.getRight(), yForDb (*lines.floorDb), 1.0f, 2.0f, 3.0f);
        }

        g.setColour (juce::Colour (gate::colour::threshold));
        dashedLine (g, area.getX(), area.getRight(), yForDb (lines.thresholdDb), look.thresholdWidth, look.dashOn, look.dashOff);

        if (isStudioLike (style) && lines.closeDb.has_value())
        {
            g.setColour (juce::Colour (gate::colour::threshold).withAlpha (0.5f));
            dashedLine (g, area.getX(), area.getRight(), yForDb (*lines.closeDb), 1.0f, 2.0f, 4.0f);
        }

        // The S2's open strip along the bottom, where the gate turns down 3 dB or less.
        if (style == Style::pedal)
        {
            const auto n = numFrames();
            g.setColour (juce::Colour (gate::colour::open));

            for (int i = 0, start = -1; i <= n; ++i)
            {
                const auto open = i < n && frameAt (i).reductionDb <= reducedDb;

                if (open && start < 0)
                    start = i;

                if (! open && start >= 0)
                {
                    const auto xa = area.getX() + (float) start * area.getWidth() / (float) juce::jmax (1, n - 1);
                    const auto xb = area.getX() + (float) i * area.getWidth() / (float) juce::jmax (1, n - 1);
                    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xa, area.getBottom() - (float) gate::s2OpenStripH, xb, area.getBottom()));
                    start = -1;
                }
            }

            // The gain reduction now: a meter on the right, filling down from the top.
            const auto meter = juce::Rectangle<float> (area.getRight() - 6.0f - (float) gate::grMeterW, area.getY() + 6.0f, (float) gate::grMeterW, area.getHeight() - 12.0f);
            g.setColour (juce::Colour (0xff1A1A1E));
            g.fillRoundedRectangle (meter, 2.0f);
            const auto now = n > 0 ? frameAt (n - 1).reductionDb : 0.0f;
            const auto filled = meter.withHeight (juce::jmin (90.0f, now) / 90.0f * meter.getHeight());

            if (filled.getHeight() > 0.0f)
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (gate::colour::grMeterTop), filled.getX(), filled.getY(),
                                                         juce::Colour (gate::colour::grMeterBottom), filled.getX(), filled.getBottom(), false));
                g.fillRoundedRectangle (filled, 2.0f);
            }
        }

        paintLabels (g, area);
    }
}

} // namespace encore
