// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/PedalEqCurve.h"

#include "ui/kit/ClickFocus.h"
#include "ui/theme/Paint.h"

#include "ui/kit/PedalEqFace.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreTheme.h"
#include "ui/theme/FocusRings.h"

namespace encore::kit
{

namespace fx = theme::fx;

namespace
{
    constexpr double lowHz = 20.0, decades = 3.0;            // 20 Hz ... 20 kHz
    constexpr float designW = 600.0f, designH = 104.0f;      // fx-g7-face.json "curve"
    constexpr float midY = 52.0f, halfSpan = 46.0f;          // y = 52 - clamp(dB, ±15) / 15 * 46
    constexpr float wellRadius = 6.0f;
    constexpr float labelPadX = 3.0f, labelPadBottom = 3.0f, labelH = 11.0f;
    constexpr float rangePadTop = 4.0f, rangePadRight = 6.0f;
    constexpr float readoutTop = 6.0f, readoutGap = 10.0f, readoutMaxX = 500.0f, readoutH = 19.0f, readoutPadX = 8.0f;
    constexpr float readoutRadius = 5.0f;

    const theme::type::Style labelStyle { 9.5f, theme::type::Weight::regular, 0.0f, false, true };   // tabular
    const theme::type::Style readoutStyle { 10.5f, theme::type::Weight::regular, 0.0f, false, true };

    const juce::String& dot()
    {
        static const juce::String text (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        return text;
    }

    juce::String frequencyName (double hz)
    {
        return hz < 1000.0 ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000.0, 1) + " kHz";
    }

    juce::String gainText (float db)
    {
        const auto r = std::round (db * 10.0f) / 10.0f;

        if (std::abs (r) < 0.05f)
            return "0.0 dB";

        return (r > 0.0f ? juce::String ("+") : juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"))) + juce::String (std::abs (r), 1) + " dB";
    }

    const char* const gridLabels[] { "100", "200", "400", "800", "1.6k", "3.2k", "6.4k" };
}

//==============================================================================
/** A band's point: the grab area round the dot. Paints nothing (the curve does). */
class PedalEqCurve::Handle final : public juce::Component,
                                   public juce::SettableTooltipClient
{
public:
    Handle (PedalEqCurve& c, int i) : curve (c), index (i)
    {
        clickFocus::allow (*this);   // a click selects it for the arrows (Adrian, 5 Dec)
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setTooltip ("Drag a point up or down" + dot() + "double-click for 0 dB");
    }

    ~Handle() override
    {
        // Going (a patch change rebuilds the panel, or the app quits) with the
        // keys: let go; the show gets them back later, if it's still there.
        clickFocus::releaseWhileGoing (*this);
    }

    bool isDragging() const noexcept { return dragging; }

    bool hitTest (int x, int y) override
    {
        // 26 px across for a mouse, 44 for a touch press (Adrian, 3 Dec).
        const auto touch = juce::Desktop::getInstance().getMainMouseSource().isTouch();
        return getLocalBounds().toFloat().getCentre().getDistanceFrom ({ (float) x, (float) y }) <= grabRadius (touch);
    }

    void mouseEnter (const juce::MouseEvent&) override { curve.repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { curve.repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (curve.onPointMenu != nullptr)
                curve.onPointMenu (index, *this);

            return;
        }

        clickFocus::take (*this);
        dragging = true;
        startDb = curve.points[(size_t) index].gainDb;

        if (curve.onPointDragging != nullptr)
            curve.onPointDragging (index);

        curve.setReadoutFor (index);
        curve.repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging)
            return;

        const auto pxPerDb = halfSpan / 15.0f * ((float) curve.getHeight() / designH);
        set (PedalEqFace::dragWithCatch (startDb, (float) -e.getDistanceFromDragStartY(), pxPerDb));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! dragging)
            return;

        dragging = false;
        curve.setReadoutFor (-1);

        if (curve.onPointDragging != nullptr)
            curve.onPointDragging (-1);

        curve.repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            set (0.0f);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto db = curve.points[(size_t) index].gainDb;
        const auto fine = key.getModifiers().isShiftDown();

        if (key.isKeyCode (juce::KeyPress::upKey))         set (db + (fine ? 0.1f : 0.5f));
        else if (key.isKeyCode (juce::KeyPress::downKey))  set (db - (fine ? 0.1f : 0.5f));
        else if (key.isKeyCode (juce::KeyPress::pageUpKey))   set (db + 3.0f);
        else if (key.isKeyCode (juce::KeyPress::pageDownKey)) set (db - 3.0f);
        else if (key.isKeyCode (juce::KeyPress::deleteKey) || key.isKeyCode (juce::KeyPress::backspaceKey)) set (0.0f);
        else if (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::rightKey))
        {
            // The neighbour point takes the selection (the keys stay off the set list).
            const auto next = juce::jlimit (0, numPoints - 1, index + (key.isKeyCode (juce::KeyPress::leftKey) ? -1 : 1));

            if (next != index && clickFocus::holder() == this)
                clickFocus::take (*curve.handles[(size_t) next]);
            else if (next != index)
                curve.handles[(size_t) next]->grabKeyboardFocus();
        }
        else if (key.isKeyCode (juce::KeyPress::escapeKey) && clickFocus::holder() == this)
            clickFocus::release (*this);
        else return false;

        return true;
    }

    void focusGained (FocusChangeType) override
    {
        clickFocus::arrived (*this);   // only a click gives a point the keys
        curve.repaint();
    }
    void focusLost (FocusChangeType) override   { curve.repaint(); }

    /** "800 Hz +6.0 dB, on expression pedal 2" (README §7). */
    void updateTitle()
    {
        const auto& p = curve.points[(size_t) index];
        setTitle (frequencyName (p.frequency) + " " + gainText (p.gainDb)
                  + (p.pedal > 0 ? ", on expression pedal " + juce::String (p.pedal) : juce::String()));
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Value final : public juce::AccessibilityRangedNumericValueInterface
        {
            explicit Value (Handle& h) : handle (h) {}
            bool isReadOnly() const override { return false; }
            double getCurrentValue() const override { return handle.curve.points[(size_t) handle.index].gainDb; }
            void setValue (double v) override { handle.set ((float) v); }
            AccessibleValueRange getRange() const override { return { { -15.0, 15.0 }, 0.1 }; }
            Handle& handle;
        };

        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions{},
                                                             juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
    }

private:
    void set (float db)
    {
        const auto value = juce::jlimit (-15.0f, 15.0f, std::round (db * 10.0f) / 10.0f);
        auto& p = curve.points[(size_t) index];

        if (juce::approximatelyEqual (value, p.gainDb))
            return;

        // The dot moves with the gain at once; the response follows from the owner.
        p.shownDb += value - p.gainDb;
        p.gainDb = value;
        updateTitle();
        curve.layOutHandles();
        curve.repaint();

        if (curve.onPointMoved != nullptr)
            curve.onPointMoved (index, value);
    }

    PedalEqCurve& curve;
    const int index;
    bool dragging = false;
    float startDb = 0.0f;
};

//==============================================================================
PedalEqCurve::PedalEqCurve()
{
    setTitle ("Pedal EQ response curve");

    for (int i = 0; i < numPoints; ++i)
    {
        handles[(size_t) i] = std::make_unique<Handle> (*this, i);
        addAndMakeVisible (*handles[(size_t) i]);
        handles[(size_t) i]->updateTitle();
    }

    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setSize ((int) designW, (int) designH);
}

PedalEqCurve::~PedalEqCurve() = default;

double PedalEqCurve::frequencyAt (int index, int n) noexcept
{
    return n <= 1 ? lowHz : lowHz * std::pow (10.0, decades * index / (double) (n - 1));
}

float PedalEqCurve::grabRadius (bool touch) noexcept
{
    return 0.5f * (float) (touch ? fx::size::curvePointTouch : fx::size::curvePointGrab);
}

float PedalEqCurve::xForFrequency (double hz) const noexcept
{
    return (float) getWidth() * (float) (std::log10 (juce::jmax (lowHz, hz) / lowHz) / decades);
}

float PedalEqCurve::yForDb (float db) const noexcept
{
    return (midY - juce::jlimit (-15.0f, 15.0f, db) / 15.0f * halfSpan) * (float) getHeight() / designH;
}

void PedalEqCurve::setResponse (std::vector<float> decibels)
{
    if (decibels == response)
        return;

    response = std::move (decibels);
    rebuild();
    repaint();
}

void PedalEqCurve::setPoints (const std::array<Point, numPoints>& newPoints)
{
    // A point being dragged keeps its own value (the drag owns it until it ends).
    auto next = newPoints;

    for (int i = 0; i < numPoints; ++i)
        if (handles[(size_t) i]->isDragging())
            next[(size_t) i] = points[(size_t) i];

    if (next == points)
        return;

    points = next;

    for (auto& h : handles)
        h->updateTitle();

    layOutHandles();
    repaint();
}

void PedalEqCurve::setOn (bool shouldBeOn)
{
    if (on != shouldBeOn)
    {
        on = shouldBeOn;
        repaint();
    }
}

void PedalEqCurve::setReadoutFor (int index)
{
    if (readout != index)
    {
        readout = index;
        repaint();
    }
}

juce::String PedalEqCurve::getReadoutText() const
{
    if (! juce::isPositiveAndBelow (readout, numPoints))
        return {};

    const auto& p = points[(size_t) readout];
    return frequencyName (p.frequency) + dot() + gainText (p.gainDb) + (p.pedal > 0 ? dot() + "EXP " + juce::String (p.pedal) : juce::String());
}

juce::Component* PedalEqCurve::getPoint (int index) const
{
    return juce::isPositiveAndBelow (index, numPoints) ? handles[(size_t) index].get() : nullptr;
}

void PedalEqCurve::resized()
{
    rebuild();
    layOutHandles();
}

void PedalEqCurve::layOutHandles()
{
    const auto size = (float) fx::size::curvePointTouch;   // big enough for a touch press; hitTest narrows it for a mouse

    for (int i = 0; i < numPoints; ++i)
    {
        const auto& p = points[(size_t) i];
        handles[(size_t) i]->setBounds (juce::Rectangle<float> (size, size)
                                            .withCentre ({ xForFrequency (p.frequency), yForDb (p.shownDb) })
                                            .toNearestInt());
    }
}

void PedalEqCurve::rebuild()
{
    curve.clear();
    fill.clear();

    if (response.size() < 2 || getWidth() <= 0)
        return;

    const auto n = (int) response.size();

    for (int i = 0; i < n; ++i)
    {
        const auto x = (float) getWidth() * (float) i / (float) (n - 1);
        const auto y = yForDb (response[(size_t) i]);

        if (i == 0)
            curve.startNewSubPath (x, y);
        else
            curve.lineTo (x, y);
    }

    // The fill: between the response and 0 dB.
    fill = curve;
    fill.lineTo ((float) getWidth(), yForDb (0.0f));
    fill.lineTo (0.0f, yForDb (0.0f));
    fill.closeSubPath();
}

void PedalEqCurve::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const auto alpha = on ? 1.0f : fx::colour::offCurveAlpha;

    // The well.
    g.setColour (juce::Colour (fx::colour::curveWell));
    g.fillRoundedRectangle (r, wellRadius);
    g.setColour (juce::Colour (fx::colour::curveWellBorder));
    g.drawRoundedRectangle (r.reduced (0.5f), wellRadius - 0.5f, 1.0f);

    // Grid at the bands' frequencies, their labels; the 0 dB line; "±15 dB".
    const auto labelFont = theme::font (labelStyle);
    g.setFont (labelFont);

    for (int i = 0; i < numPoints; ++i)
    {
        const auto x = std::round (xForFrequency (points[(size_t) i].frequency)) + 0.5f;
        g.setColour (juce::Colour (fx::colour::curveGrid).withMultipliedAlpha (alpha));
        g.drawLine (x, 1.0f, x, r.getBottom() - 1.0f, 1.0f);
        g.setColour (juce::Colour (fx::colour::curveLabel).withMultipliedAlpha (alpha));
        g.drawText (gridLabels[i], juce::Rectangle<float> (x - 0.5f + labelPadX, r.getBottom() - labelPadBottom - labelH, 40.0f, labelH),
                    juce::Justification::centredLeft, false);
    }

    const auto rangeText = juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + "15 dB";
    g.drawText (rangeText, juce::Rectangle<float> (r.getRight() - rangePadRight - 60.0f, rangePadTop, 60.0f, labelH),
                juce::Justification::centredRight, false);

    const auto zeroY = std::round (yForDb (0.0f)) + 0.5f;
    g.setColour (juce::Colour (fx::colour::curveZero).withMultipliedAlpha (alpha));
    g.drawLine (1.0f, zeroY, r.getRight() - 1.0f, zeroY, 1.0f);

    // The response.
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (getLocalBounds().reduced (1));
        g.setColour (juce::Colour (fx::colour::curveFill).withMultipliedAlpha (alpha));
        g.fillPath (fill);
        g.setColour (juce::Colour (fx::colour::curveLine).withMultipliedAlpha (alpha));
        g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // The points: an 11 px dot, a 1 px dark ring and a small drop shadow.
    for (int i = 0; i < numPoints; ++i)
    {
        const auto& h = *handles[(size_t) i];
        const auto active = h.isMouseOverOrDragging() || h.isDragging();
        const auto exp = points[(size_t) i].pedal > 0;
        const auto colour = exp ? (active ? fx::colour::expBlueActive : fx::colour::expBlue)
                                : (active ? fx::colour::curvePointActive : fx::colour::curvePoint);
        const auto centre = h.getBounds().toFloat().getCentre();
        const auto d = (float) fx::size::curvePointDot;
        const auto dotArea = juce::Rectangle<float> (d, d).withCentre (centre);

        g.setColour (juce::Colours::black.withAlpha (0.7f * alpha * 0.5f));
        g.fillEllipse (dotArea.translated (0.0f, 1.0f).expanded (1.0f));
        g.setColour (juce::Colour (fx::colour::curvePointRing).withMultipliedAlpha (alpha));
        g.fillEllipse (dotArea.expanded (1.0f));
        g.setColour (juce::Colour (colour).withMultipliedAlpha (alpha));
        g.fillEllipse (dotArea);

        // Holding the keys (from a click): the ring says where the arrows go
        // (decision 0071's exception to 0059).
        if (h.hasKeyboardFocus (false))
        {
            const auto ring = dotArea.expanded ((float) fx::size::focusRingGap + 1.0f);
            theme::paint::focusRingAt (g, ring, ring.getWidth() * 0.5f, 2.0f, true);
        }
    }

    // The readout while a point or its fader is dragged.
    if (const auto text = getReadoutText(); text.isNotEmpty())
    {
        const auto font = theme::font (readoutStyle);
        const auto w = theme::textWidth (font, text) + 2.0f * readoutPadX;
        const auto x = juce::jmin (xForFrequency (points[(size_t) readout].frequency) + readoutGap, readoutMaxX);
        const auto box = juce::Rectangle<float> (x, readoutTop, w, readoutH);
        g.setColour (juce::Colour (fx::colour::readoutFill));
        g.fillRoundedRectangle (box, readoutRadius);
        g.setColour (juce::Colour (fx::colour::readoutBorder));
        g.drawRoundedRectangle (box.reduced (0.5f), readoutRadius - 0.5f, 1.0f);
        g.setColour (juce::Colour (fx::colour::readoutText));
        g.setFont (font);
        g.drawText (text, box, juce::Justification::centred, false);
    }
}

} // namespace encore::kit
