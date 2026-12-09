// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/PedalGateFace.h"

#include "ui/kit/AmpArt.h"
#include "ui/kit/ClickFocus.h"
#include "ui/kit/FxArt.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreTheme.h"
#include "ui/theme/Paint.h"

namespace encore::kit
{

namespace s2 = theme::fx::s2;
namespace g7 = theme::fx::g7;   // the treadle's frames (shared)

namespace
{
    constexpr float shadowMargin = 32.0f;   // pgate_shadow.png is drawn at (-32, -32), 224 x 274

    // fx-s2-face.json: the hit areas.
    const juce::Rectangle<float> detectHit { 12.2f, 6.7f, 14.4f, 20.0f }, modeHit { 133.3f, 6.7f, 14.4f, 20.0f };
    const juce::Rectangle<float> treadleHit { 0.0f, 131.0f, 160.0f, 79.0f };

    juce::Point<float> knobCentre (int knob)
    {
        return { knob == PedalGateFace::threshold ? s2::thresholdKnobX : s2::decayKnobX, s2::knobY };
    }

    juce::Rectangle<float> knobHit (int knob)
    {
        return juce::Rectangle<float> (s2::knobHitDiameter, s2::knobHitDiameter).withCentre (knobCentre (knob));
    }

    const juce::String& dot()
    {
        static const juce::String text (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        return text;
    }

    /** The knob picture as an S2 that's off draws it (brightness 0.55; it has
        no colour for the saturation to take), made once. */
    juce::Image knobOff()
    {
        static juce::Image off;

        if (off.isNull())
        {
            const auto source = ampArt::get ("knob_black.png");

            if (source.isValid())
            {
                off = source.convertedToFormat (juce::Image::ARGB);
                off.duplicateIfShared();
                juce::Image::BitmapData data (off, juce::Image::BitmapData::readWrite);

                for (int y = 0; y < data.height; ++y)
                    for (int x = 0; x < data.width; ++x)
                    {
                        const auto c = data.getPixelColour (x, y);   // unpremultiplied
                        const auto k = theme::fx::colour::offBrightness;
                        data.setPixelColour (x, y, juce::Colour::fromRGBA ((juce::uint8) juce::roundToInt (c.getRed() * k),
                                                                           (juce::uint8) juce::roundToInt (c.getGreen() * k),
                                                                           (juce::uint8) juce::roundToInt (c.getBlue() * k), c.getAlpha()));
                    }
            }
        }

        return off;
    }
}

//==============================================================================
/** A knob's hit circle: drag, double-click, keys after a click, right-click.
    Paints nothing (the face does, from its state). */
class PedalGateFace::KnobControl final : public juce::Component,
                                         public juce::SettableTooltipClient
{
public:
    KnobControl (PedalGateFace& f, int k) : face (f), knob (k)
    {
        clickFocus::allow (*this);   // a click gives it the keys (U2 correction 1)
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);   // no hover mark (README §10, Proposed)
        setTitle (knobName (knob));
        update();
    }

    ~KnobControl() override
    {
        clickFocus::releaseWhileGoing (*this);
    }

    bool hitTest (int x, int y) override
    {
        // The hit circle (fx-s2-face.json "hit": a circle, 37.8 face px).
        const auto centre = getLocalBounds().toFloat().getCentre();
        return centre.getDistanceFrom ({ (float) x, (float) y }) <= (float) getWidth() * 0.5f;
    }

    bool isDragging() const noexcept { return dragging; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (face.onKnobMenu != nullptr)
                face.onKnobMenu (knob, *this);

            return;
        }

        clickFocus::take (*this);
        dragging = true;
        startValue = face.state.value[(size_t) knob];

        if (face.onKnobDragging != nullptr)
            face.onKnobDragging (knob);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging)
            set (dragValue (startValue, (float) -e.getDistanceFromDragStartY()));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! dragging)
            return;

        dragging = false;

        if (face.onKnobDragging != nullptr)
            face.onKnobDragging (-1);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            set (defaultValue (knob));
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        // fx-s2-face.json: Up/Right +0.5, Down/Left -0.5, Shift 0.1.
        const auto value = face.state.value[(size_t) knob];
        const auto step = key.getModifiers().isShiftDown() ? 0.1f : 0.5f;

        if (key.isKeyCode (juce::KeyPress::upKey) || key.isKeyCode (juce::KeyPress::rightKey))         set (value + step);
        else if (key.isKeyCode (juce::KeyPress::downKey) || key.isKeyCode (juce::KeyPress::leftKey))   set (value - step);
        else if (key.isKeyCode (juce::KeyPress::escapeKey) && clickFocus::holder() == this)            clickFocus::release (*this);
        else return false;

        return true;
    }

    void focusGained (FocusChangeType) override
    {
        clickFocus::arrived (*this);   // only a click gives a knob the keys
        face.repaintFace (knobHit (knob).expanded (5.0f));
    }

    void focusLost (FocusChangeType) override { face.repaintFace (knobHit (knob).expanded (5.0f)); }

    /** The tooltip and the accessible description follow the state. */
    void update()
    {
        const auto pedal = face.state.pedal[(size_t) knob];
        setDescription (pedal > 0 ? "on expression pedal " + juce::String (pedal) : juce::String());

        if (knob == threshold && face.state.thresholdDimmed)
            setTooltip ("Threshold comes from " + (face.state.leaderName.isNotEmpty() ? face.state.leaderName : juce::String ("the leader"))
                        + " while this gate follows it");
        else
            setTooltip ("Drag up or down" + dot() + "double-click resets" + dot()
                        + juce::String (juce::CharPointer_UTF8 ("after a click \xe2\x86\x91 \xe2\x86\x93 0.5, Shift 0.1. "))
                        + "Right-click to assign an expression pedal");
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Value final : public juce::AccessibilityRangedNumericValueInterface
        {
            explicit Value (KnobControl& k) : control (k) {}
            bool isReadOnly() const override { return false; }
            double getCurrentValue() const override { return control.face.state.value[(size_t) control.knob]; }
            void setValue (double v) override { control.set ((float) v); }
            AccessibleValueRange getRange() const override { return { { 0.0, 10.0 }, 0.1 }; }
            KnobControl& control;
        };

        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions{},
                                                             juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
    }

private:
    void set (float v)
    {
        const auto value = juce::jlimit (0.0f, 10.0f, std::round (v * 10.0f) / 10.0f);

        if (juce::approximatelyEqual (value, face.state.value[(size_t) knob]))
            return;

        auto s = face.state;
        s.value[(size_t) knob] = value;
        face.setState (s);

        if (face.onKnobTurned != nullptr)
            face.onKnobTurned (knob, value);
    }

    PedalGateFace& face;
    const int knob;
    bool dragging = false;
    float startValue = 0.0f;
};

//==============================================================================
/** Detect or Mode: a click toggles. Mouse only (U2 correction 1). */
class PedalGateFace::Switch final : public juce::Component,
                                    public juce::SettableTooltipClient
{
public:
    Switch (PedalGateFace& f, bool isDetect) : face (f), detect (isDetect)
    {
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (detect ? "Detect" : "Mode");
        setTooltip (detect ? "Detect: listen to the input, or to the clean guitar"
                           : "Mode: Hard mutes, Soft turns the noise down gently");
    }

    juce::Rectangle<float> hit() const { return detect ? detectHit : modeHit; }

    void mouseEnter (const juce::MouseEvent&) override { face.repaintFace (hit().expanded (2.0f)); }
    void mouseExit (const juce::MouseEvent&) override  { face.repaintFace (hit().expanded (2.0f)); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() && getLocalBounds().contains (e.getPosition()))
            toggle();
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Text final : public juce::AccessibilityTextValueInterface
        {
            explicit Text (Switch& s) : sw (s) {}
            bool isReadOnly() const override { return true; }
            juce::String getCurrentValueAsString() const override
            {
                return sw.detect ? juce::String (sw.face.state.guitar ? "Guitar" : "Input") : juce::String (sw.face.state.soft ? "Soft" : "Hard");
            }
            void setValueAsString (const juce::String&) override {}
            Switch& sw;
        };

        juce::AccessibilityActions actions;
        actions.addAction (juce::AccessibilityActionType::press, [this] { toggle(); });

        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button, std::move (actions),
                                                             juce::AccessibilityHandler::Interfaces { std::make_unique<Text> (*this) });
    }

private:
    void toggle()
    {
        auto s = face.state;

        if (detect)
            s.guitar = ! s.guitar;
        else
            s.soft = ! s.soft;

        face.setState (s);

        if (detect && face.onDetectChanged != nullptr)
            face.onDetectChanged (s.guitar);
        else if (! detect && face.onModeChanged != nullptr)
            face.onModeChanged (s.soft);
    }

    PedalGateFace& face;
    const bool detect;
};

//==============================================================================
/** The treadle: press and release (the motion is the face's). Mouse only. */
class PedalGateFace::Treadle final : public juce::Component,
                                     public juce::SettableTooltipClient
{
public:
    explicit Treadle (PedalGateFace& f) : face (f)
    {
        setWantsKeyboardFocus (false);   // the foot, never the keys
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle ("S2 on/off");
        setTooltip ("S2 on/off");
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;

        held = true;
        face.motion.press();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (held && ! getLocalBounds().contains (e.getPosition()))
        {
            held = false;   // leaving while held lets go without toggling
            face.releaseTreadle (false);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! held)
            return;

        held = false;
        face.releaseTreadle (getLocalBounds().contains (e.getPosition()));
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        juce::AccessibilityActions actions;
        actions.addAction (juce::AccessibilityActionType::press, [this]
        {
            if (face.onTreadleToggled != nullptr)
                face.onTreadleToggled();
        });

        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::toggleButton, std::move (actions));
    }

private:
    PedalGateFace& face;
    bool held = false;
};

//==============================================================================
PedalGateFace::PedalGateFace (Mode m) : mode (m)
{
    setOpaque (false);

    if (mode == Mode::interactive)
    {
        for (int k = 0; k < numKnobs; ++k)
        {
            knobs[(size_t) k] = std::make_unique<KnobControl> (*this, k);
            addAndMakeVisible (*knobs[(size_t) k]);
        }

        detectSwitch = std::make_unique<Switch> (*this, true);
        modeSwitch = std::make_unique<Switch> (*this, false);
        treadle = std::make_unique<Treadle> (*this);
        addAndMakeVisible (*detectSwitch);
        addAndMakeVisible (*modeSwitch);
        addAndMakeVisible (*treadle);
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);
        setTitle ("S2 (Pedal Gate)");
    }
    else
    {
        setInterceptsMouseClicks (false, false);
        setAccessible (false);   // the tile is the button and says what it is
    }

    setScale (scale);
}

PedalGateFace::~PedalGateFace() = default;

float PedalGateFace::marginFor (float faceScale) noexcept
{
    return std::ceil (shadowMargin * faceScale);
}

juce::Rectangle<int> PedalGateFace::boundsFor (float faceScale)
{
    const auto margin = marginFor (faceScale);
    return { juce::roundToInt (s2::faceW * faceScale + 2.0f * margin), juce::roundToInt (s2::faceH * faceScale + 2.0f * margin) };
}

void PedalGateFace::setScale (float faceScale)
{
    scale = juce::jmax (0.05f, faceScale);
    setSize (boundsFor (scale).getWidth(), boundsFor (scale).getHeight());
    resized();
    repaint();
}

juce::Rectangle<float> PedalGateFace::getFaceArea() const noexcept
{
    return toLocal ({ 0.0f, 0.0f, s2::faceW, s2::faceH });
}

juce::Rectangle<float> PedalGateFace::toLocal (juce::Rectangle<float> f) const noexcept
{
    const auto margin = marginFor (scale);
    return { margin + f.getX() * scale, margin + f.getY() * scale, f.getWidth() * scale, f.getHeight() * scale };
}

void PedalGateFace::setTileTreadle (bool shouldUseTile)
{
    if (tileTreadle != shouldUseTile)
    {
        tileTreadle = shouldUseTile;
        repaint();
    }
}

void PedalGateFace::resized()
{
    if (mode != Mode::interactive)
        return;

    for (int k = 0; k < numKnobs; ++k)
        knobs[(size_t) k]->setBounds (toLocal (knobHit (k)).toNearestInt());

    detectSwitch->setBounds (toLocal (detectHit).toNearestInt());
    modeSwitch->setBounds (toLocal (modeHit).toNearestInt());
    treadle->setBounds (toLocal (treadleHit).toNearestInt());
}

void PedalGateFace::setState (const State& newState)
{
    if (newState == state)
        return;

    const auto old = state;
    state = newState;

    if (old.on != state.on)
    {
        repaint();
    }
    else
    {
        for (int k = 0; k < numKnobs; ++k)
            if (! juce::approximatelyEqual (old.value[(size_t) k], state.value[(size_t) k]) || old.pedal[(size_t) k] != state.pedal[(size_t) k])
                repaintFace (knobHit (k).expanded (3.0f));

        if (old.thresholdDimmed != state.thresholdDimmed)  repaintFace (knobHit (threshold).expanded (3.0f));
        if (old.guitar != state.guitar)                    repaintFace (detectHit.expanded (2.0f));
        if (old.soft != state.soft)                        repaintFace (modeHit.expanded (2.0f));
        if (old.open != state.open)                        repaintFace (juce::Rectangle<float> (s2::ledImage, s2::ledImage).withCentre ({ s2::openLedX, s2::ledY }));
    }

    if (mode == Mode::interactive)
        for (auto& k : knobs)
            k->update();
}

void PedalGateFace::repaintFace (juce::Rectangle<float> faceRect)
{
    repaint (toLocal (faceRect).getSmallestIntegerContainer().expanded (1));
}

void PedalGateFace::repaintTreadle()
{
    repaintFace (treadleHit.withTop (g7::frameTop).expanded (2.0f));
}

void PedalGateFace::releaseTreadle (bool toggle)
{
    motion.release();

    if (toggle && onTreadleToggled != nullptr)
        onTreadleToggled();   // the owner may rebuild things: last
}

juce::String PedalGateFace::knobName (int knob)
{
    return knob == threshold ? "Threshold" : knob == decay ? "Decay" : juce::String();
}

float PedalGateFace::defaultValue (int knob) noexcept
{
    return knob == threshold ? 3.0f : 4.0f;   // PedalGateBlock's defaults
}

float PedalGateFace::angleFor (float value) noexcept
{
    return s2::knobAngleMin + (s2::knobAngleMax - s2::knobAngleMin) * juce::jlimit (0.0f, 10.0f, value) / 10.0f;
}

float PedalGateFace::dragValue (float startValue, float dragUpPx) noexcept
{
    constexpr float pxForTravel = 250.0f;
    return juce::jlimit (0.0f, 10.0f, std::round ((startValue + dragUpPx / pxForTravel * 10.0f) * 10.0f) / 10.0f);
}

juce::Component* PedalGateFace::getKnob (int knob) const
{
    return juce::isPositiveAndBelow (knob, (int) numKnobs) && knobs[(size_t) knob] != nullptr ? knobs[(size_t) knob].get() : nullptr;
}

juce::Component* PedalGateFace::getDetectSwitch() const { return detectSwitch.get(); }
juce::Component* PedalGateFace::getModeSwitch() const   { return modeSwitch.get(); }
juce::Component* PedalGateFace::getTreadle() const      { return treadle.get(); }

//==============================================================================
void PedalGateFace::paintLayer (juce::Graphics& g, const juce::String& file, juce::Rectangle<float> faceRect, bool dimmable) const
{
    const auto isOff = dimmable && ! state.on;
    const auto full = isOff ? fxArt::off ("s2/" + file) : fxArt::get ("s2/" + file);

    if (full.isValid())
    {
        const auto dest = toLocal (faceRect);
        const auto device = dest.getWidth() * (float) g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto image = fxArt::halved ("s2/" + file, fxArt::levelFor (full.getWidth(), device), isOff);
        g.setOpacity (1.0f);
        g.drawImage (image, dest, juce::RectanglePlacement::stretchToFit);
    }
}

void PedalGateFace::paintKnob (juce::Graphics& g, int knob) const
{
    // knob_black.png at 38 face px; it never turns, only the pointer (fx-s2-face.json).
    const auto centre = knobCentre (knob);
    const auto image = state.on ? ampArt::get ("knob_black.png") : knobOff();
    const auto alpha = knob == threshold && state.thresholdDimmed ? s2::dimmedAlpha : 1.0f;

    if (image.isValid())
    {
        g.setOpacity (alpha);
        g.drawImage (image, toLocal (juce::Rectangle<float> (s2::knobSize, s2::knobSize).withCentre (centre)), juce::RectanglePlacement::stretchToFit);
    }

    // The pointer: 1.6 px from 8.4 to 17.4 out, rounded; white, blue on an expression pedal (white when off).
    const auto angle = juce::degreesToRadians (angleFor (state.value[(size_t) knob]));
    const auto from = centre.getPointOnCircumference (s2::pointerFrom, angle);
    const auto to = centre.getPointOnCircumference (s2::pointerTo, angle);
    const auto colour = state.on && state.pedal[(size_t) knob] > 0 ? s2::pointerExp : s2::pointer;
    juce::Path line;
    line.startNewSubPath (from);
    line.lineTo (to);
    const auto transform = juce::AffineTransform::scale (scale).translated (marginFor (scale), marginFor (scale));
    g.setColour (juce::Colour (colour).withMultipliedAlpha (alpha));
    g.strokePath (line, juce::PathStrokeType (s2::pointerW * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), transform);
}

void PedalGateFace::paintFrame (juce::Graphics& g) const
{
    const juce::Rectangle<float> area { 0.0f, g7::frameTop, s2::faceW, g7::frameH };

    if (tileTreadle)
    {
        paintLayer (g, "pgate_treadle_tile.png", area);
        return;
    }

    const auto strip = juce::String ("s2/") + (motion.isPressed() ? "pgate_treadle_down_strip.png" : "pgate_treadle_strip.png");
    const auto image = fxArt::frame (strip, motion.getFrame(), g7::treadleFrames, ! state.on);

    if (image.isValid())
    {
        g.setOpacity (1.0f);
        g.drawImage (image, toLocal (area), juce::RectanglePlacement::stretchToFit);
    }
}

void PedalGateFace::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    paintLayer (g, "pgate_shadow.png", { -shadowMargin, -shadowMargin, s2::faceW + 2.0f * shadowMargin, s2::faceH + 2.0f * shadowMargin }, false);
    paintLayer (g, "pgate_body.png", { 0.0f, 0.0f, s2::faceW, s2::faceH });
    paintLayer (g, "pgate_print.png", { 0.0f, 0.0f, s2::faceW, s2::faceH });

    // Hover over a switch: its hit area 6 % lighter (the knobs show no hover mark).
    if (mode == Mode::interactive && state.on)
    {
        g.setColour (juce::Colours::white.withAlpha (theme::state::hoverLighten));

        for (auto* sw : { detectSwitch.get(), modeSwitch.get() })
            if (sw->isMouseOver())
                g.fillRect (toLocal (sw->hit()));
    }

    // Switches: Detect up Input, down Guitar; Mode up Hard, down Soft.
    paintLayer (g, state.guitar ? "pgate_slide_down.png" : "pgate_slide_up.png", { s2::detectX, s2::switchY, 9.0f, 15.0f });
    paintLayer (g, state.soft ? "pgate_slide_down.png" : "pgate_slide_up.png", { s2::modeX, s2::switchY, 9.0f, 15.0f });

    // LEDs: ON (red) while on; OPEN (amber) while on and open.
    const auto led = [] (float x) { return juce::Rectangle<float> (s2::ledImage, s2::ledImage).withCentre ({ x, s2::ledY }); };
    paintLayer (g, state.on ? "pgate_led_red_on.png" : "pgate_led_red_off.png", led (s2::onLedX));
    paintLayer (g, state.on && state.open ? "pgate_led_amber_on.png" : "pgate_led_amber_off.png", led (s2::openLedX));

    for (int k = 0; k < numKnobs; ++k)
        paintKnob (g, k);

    paintFrame (g);

    // A knob holding the keys (from a click): a 2 px ring 3 px outside its hit circle (fx-s2-focus-knob: 78 px across at 1.8).
    if (mode == Mode::interactive)
        for (int k = 0; k < numKnobs; ++k)
            if (knobs[(size_t) k]->hasKeyboardFocus (false))
            {
                const auto ring = toLocal (knobHit (k)).expanded (4.0f);
                theme::paint::focusRingAt (g, ring, ring.getWidth() * 0.5f, 2.0f, true);
            }
}

} // namespace encore::kit
