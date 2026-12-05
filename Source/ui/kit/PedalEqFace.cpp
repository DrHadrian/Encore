// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/PedalEqFace.h"

#include "ui/kit/ClickFocus.h"

#include "ui/kit/FxArt.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreTheme.h"
#include "ui/theme/FocusRings.h"

namespace encore::kit
{

namespace g7 = theme::fx::g7;

namespace
{
    constexpr float shadowMargin = 32.0f;   // geq_shadow.png is drawn at (-32, -32), 224 x 274

    const juce::String& minusSign()
    {
        static const juce::String text (juce::CharPointer_UTF8 ("\xe2\x88\x92"));   // U+2212
        return text;
    }

    juce::String inputName (int input)
    {
        static const char* const names[] { "Pad -6 dB", "Normal", "Boost +6 dB" };
        return juce::String (names[juce::jlimit (0, 2, input)]).replace ("-", minusSign());
    }

    // fx-g7-face.json: the switches' hit areas and the treadle's.
    const juce::Rectangle<float> qHit { 13.0f, 5.0f, 36.0f, 22.0f }, inputHit { 111.0f, 5.0f, 36.0f, 22.0f };
    const juce::Rectangle<float> treadleHit { 0.0f, 131.0f, 160.0f, 79.0f };
    const juce::Rectangle<float> treadlePlate { 0.6f, 133.0f, 158.8f, 76.6f };
    constexpr float treadlePlateRadius = 9.6f;

    juce::Rectangle<float> faderHit (int index)
    {
        const auto x = g7::faderX0 + g7::faderDx * (float) index;
        return { x - g7::faderHitW * 0.5f, g7::plateTop, g7::faderHitW, g7::plateBottom - g7::plateTop };
    }
}

//==============================================================================
/** A fader's hit column: drag, double-click, keys, right-click. Paints
    nothing (the face does, from its state). */
class PedalEqFace::Fader final : public juce::Component,
                                 public juce::SettableTooltipClient
{
public:
    Fader (PedalEqFace& f, int i) : face (f), index (i)
    {
        clickFocus::allow (*this);   // a click selects it for the arrows (Adrian, 5 Dec)
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setTitle (faderName (index));
        setTooltip (faderName (index) + ". Drag (catches at 0 dB) " + dot() + " double-click for 0 dB " + dot()
                    + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x91 \xe2\x86\x93 0.5 dB, Shift 0.1 dB, Page up/down 3 dB, Delete 0 dB. "))
                    + "Right-click to assign an expression pedal");
    }

    ~Fader() override
    {
        // Going (a patch change rebuilds the panel) with the keys: hand them
        // back to the show first, or no one would have them.
        if (hasKeyboardFocus (false) || clickFocus::holder() == this)
            clickFocus::release (*this);
    }

    bool isDragging() const noexcept { return dragging; }

    void mouseEnter (const juce::MouseEvent&) override { face.repaintFace (faderHit (index).expanded (3.0f)); }
    void mouseExit (const juce::MouseEvent&) override  { face.repaintFace (faderHit (index).expanded (3.0f)); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (face.onFaderMenu != nullptr)
                face.onFaderMenu (index, *this);

            return;
        }

        if (face.mode == Mode::interactive)
            clickFocus::take (*this);

        dragging = true;
        startDb = face.state.db[(size_t) index];

        if (face.onFaderDragging != nullptr)
            face.onFaderDragging (index);

        face.repaintFace (faderHit (index).expanded (3.0f));
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging)
            return;

        // Relative, as a real fader under the finger: the cap follows the
        // drag, never jumps to the click; 0 dB holds it for a few pixels.
        const auto pxPerDb = g7::faderHalfTravel / 15.0f * face.scale;   // screen px per dB (2.17 face px)
        set (dragWithCatch (startDb, (float) -e.getDistanceFromDragStartY(), pxPerDb));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! dragging)
            return;

        dragging = false;

        if (face.onFaderDragging != nullptr)
            face.onFaderDragging (-1);

        face.repaintFace (faderHit (index).expanded (3.0f));
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            set (0.0f);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto db = face.state.db[(size_t) index];
        const auto fine = key.getModifiers().isShiftDown();

        if (key.isKeyCode (juce::KeyPress::upKey))         set (db + (fine ? 0.1f : 0.5f));
        else if (key.isKeyCode (juce::KeyPress::downKey))  set (db - (fine ? 0.1f : 0.5f));
        else if (key.isKeyCode (juce::KeyPress::pageUpKey))   set (db + 3.0f);
        else if (key.isKeyCode (juce::KeyPress::pageDownKey)) set (db - 3.0f);
        else if (key.isKeyCode (juce::KeyPress::deleteKey) || key.isKeyCode (juce::KeyPress::backspaceKey)) set (0.0f);
        else if (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::rightKey))
        {
            // The neighbour fader takes the selection (the keys stay off the set list).
            const auto next = juce::jlimit (0, numFaders - 1, index + (key.isKeyCode (juce::KeyPress::leftKey) ? -1 : 1));

            if (next != index && clickFocus::holder() == this)
                clickFocus::take (*face.faders[(size_t) next]);
            else if (next != index)
                face.faders[(size_t) next]->grabKeyboardFocus();
        }
        else if (key.isKeyCode (juce::KeyPress::escapeKey) && clickFocus::holder() == this)
            clickFocus::release (*this);
        else return false;

        return true;
    }

    void focusGained (FocusChangeType) override { face.repaintFace (faderHit (index).expanded (4.0f)); }
    void focusLost (FocusChangeType) override   { face.repaintFace (faderHit (index).expanded (4.0f)); }

    /** "800 Hz slider, on expression pedal 2". */
    void updateTitle()
    {
        const auto pedal = face.state.pedal[(size_t) index];
        setDescription (pedal > 0 ? "on expression pedal " + juce::String (pedal) : juce::String());
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Value final : public juce::AccessibilityRangedNumericValueInterface
        {
            explicit Value (Fader& f) : fader (f) {}
            bool isReadOnly() const override { return false; }
            double getCurrentValue() const override { return fader.face.state.db[(size_t) fader.index]; }
            void setValue (double v) override { fader.set ((float) v); }
            AccessibleValueRange getRange() const override { return { { -15.0, 15.0 }, 0.1 }; }
            Fader& fader;
        };

        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions{},
                                                             juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
    }

private:
    static const juce::String& dot()
    {
        static const juce::String text (juce::CharPointer_UTF8 ("\xc2\xb7"));
        return text;
    }

    void set (float db)
    {
        // 0.1 dB steps, ±15.
        const auto value = juce::jlimit (-15.0f, 15.0f, std::round (db * 10.0f) / 10.0f);

        if (juce::approximatelyEqual (value, face.state.db[(size_t) index]))
            return;

        auto s = face.state;
        s.db[(size_t) index] = value;
        face.setState (s);

        if (face.onFaderMoved != nullptr)
            face.onFaderMoved (index, value);
    }

    PedalEqFace& face;
    const int index;
    bool dragging = false;
    float startDb = 0.0f;
};

//==============================================================================
/** The Q or Input slide switch: click, keys (fx-g7-face.json "switches"). */
class PedalEqFace::Switch final : public juce::Component,
                                  public juce::SettableTooltipClient
{
public:
    Switch (PedalEqFace& f, bool isQ) : face (f), q (isQ)
    {
        setWantsKeyboardFocus (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (q ? "Q" : "Input");
        setTooltip (q ? "Q: Classic narrows as you boost or cut, like real pedals; Wide stays broad"
                      : "Input: Pad " + minusSign() + "6 dB for hot pickups, Normal, or Boost +6 dB to push the amp");
    }

    void mouseEnter (const juce::MouseEvent&) override { face.repaintFace (hit().expanded (3.0f)); }
    void mouseExit (const juce::MouseEvent&) override  { face.repaintFace (hit().expanded (3.0f)); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || ! getLocalBounds().contains (e.getPosition()))
            return;

        if (q)
            setWide (! face.state.wide);
        else
            setInput (face.state.input + (e.position.y < (float) getHeight() * 0.5f ? 1 : -1));   // the half you click
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (q)
        {
            if (key.isKeyCode (juce::KeyPress::spaceKey)) setWide (! face.state.wide);
            else if (key.isKeyCode (juce::KeyPress::upKey)) setWide (false);
            else if (key.isKeyCode (juce::KeyPress::downKey)) setWide (true);
            else return false;
            return true;
        }

        if (key.isKeyCode (juce::KeyPress::upKey)) setInput (face.state.input + 1);
        else if (key.isKeyCode (juce::KeyPress::downKey)) setInput (face.state.input - 1);
        else return false;
        return true;
    }

    void focusGained (FocusChangeType) override { face.repaintFace (hit().expanded (4.0f)); }
    void focusLost (FocusChangeType) override   { face.repaintFace (hit().expanded (4.0f)); }

    juce::Rectangle<float> hit() const { return q ? qHit : inputHit; }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Text final : public juce::AccessibilityTextValueInterface
        {
            explicit Text (Switch& s) : sw (s) {}
            bool isReadOnly() const override { return true; }
            juce::String getCurrentValueAsString() const override
            {
                return sw.q ? juce::String (sw.face.state.wide ? "Wide" : "Classic") : inputName (sw.face.state.input);
            }
            void setValueAsString (const juce::String&) override {}
            Switch& sw;
        };

        juce::AccessibilityActions actions;
        actions.addAction (juce::AccessibilityActionType::press, [this]
        {
            if (q) setWide (! face.state.wide);
            else   setInput ((face.state.input + 1) % 3);
        });

        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button, std::move (actions),
                                                             juce::AccessibilityHandler::Interfaces { std::make_unique<Text> (*this) });
    }

private:
    void setWide (bool wide)
    {
        if (wide == face.state.wide)
            return;

        auto s = face.state;
        s.wide = wide;
        face.setState (s);

        if (face.onQChanged != nullptr)
            face.onQChanged (wide);
    }

    void setInput (int input)
    {
        input = juce::jlimit (0, 2, input);

        if (input == face.state.input)
            return;

        auto s = face.state;
        s.input = input;
        face.setState (s);

        if (face.onInputChanged != nullptr)
            face.onInputChanged (input);
    }

    PedalEqFace& face;
    const bool q;
};

//==============================================================================
/** The treadle: press and release (the motion is the face's), Enter / Space. */
class PedalEqFace::Treadle final : public juce::Component,
                                   public juce::SettableTooltipClient
{
public:
    explicit Treadle (PedalEqFace& f) : face (f)
    {
        setWantsKeyboardFocus (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle ("G7 on/off");
        setTooltip ("G7 on/off");
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;

        held = true;
        face.pressTreadle();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        // Leaving while held lets go without toggling.
        if (held && ! getLocalBounds().contains (e.getPosition()))
        {
            held = false;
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

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (! key.isKeyCode (juce::KeyPress::returnKey) && ! key.isKeyCode (juce::KeyPress::spaceKey))
            return false;

        // The same press and release as the foot, then the toggle.
        face.motion.releaseWhenDown = true;
        face.pressTreadle();
        return true;
    }

    void focusGained (FocusChangeType) override { face.repaintFace (treadlePlate.expanded (4.0f)); }
    void focusLost (FocusChangeType) override   { face.repaintFace (treadlePlate.expanded (4.0f)); }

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
    PedalEqFace& face;
    bool held = false;
};

//==============================================================================
PedalEqFace::PedalEqFace (Mode m) : mode (m)
{
    setOpaque (false);

    if (mode == Mode::interactive)
    {
        for (int i = 0; i < numFaders; ++i)
        {
            faders[(size_t) i] = std::make_unique<Fader> (*this, i);
            addAndMakeVisible (*faders[(size_t) i]);
        }

        qSwitch = std::make_unique<Switch> (*this, true);
        inputSwitch = std::make_unique<Switch> (*this, false);
        treadle = std::make_unique<Treadle> (*this);
        addAndMakeVisible (*qSwitch);
        addAndMakeVisible (*inputSwitch);
        addAndMakeVisible (*treadle);
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);
        setTitle ("G7 (Pedal EQ)");
    }
    else
    {
        setInterceptsMouseClicks (false, false);
        setAccessible (false);   // the tile is the button and says what it is
    }

    setScale (scale);
}

PedalEqFace::~PedalEqFace() = default;

float PedalEqFace::marginFor (float faceScale) noexcept
{
    // Whole pixels, so the face box lands on the pixel grid as the targets draw it.
    return std::ceil (shadowMargin * faceScale);
}

juce::Rectangle<int> PedalEqFace::boundsFor (float faceScale)
{
    const auto margin = marginFor (faceScale);
    return { juce::roundToInt (g7::faceW * faceScale + 2.0f * margin), juce::roundToInt (g7::faceH * faceScale + 2.0f * margin) };
}

void PedalEqFace::setScale (float faceScale)
{
    scale = juce::jmax (0.05f, faceScale);
    setSize (boundsFor (scale).getWidth(), boundsFor (scale).getHeight());
    resized();
    repaint();
}

juce::Rectangle<float> PedalEqFace::getFaceArea() const noexcept
{
    return toLocal ({ 0.0f, 0.0f, g7::faceW, g7::faceH });
}

juce::Rectangle<float> PedalEqFace::toLocal (juce::Rectangle<float> f) const noexcept
{
    const auto margin = marginFor (scale);
    return { margin + f.getX() * scale, margin + f.getY() * scale, f.getWidth() * scale, f.getHeight() * scale };
}

void PedalEqFace::setTileTreadle (bool shouldUseTile)
{
    if (tileTreadle != shouldUseTile)
    {
        tileTreadle = shouldUseTile;
        repaint();
    }
}

void PedalEqFace::resized()
{
    if (mode != Mode::interactive)
        return;

    for (int i = 0; i < numFaders; ++i)
        faders[(size_t) i]->setBounds (toLocal (faderHit (i)).toNearestInt());

    qSwitch->setBounds (toLocal (qHit).toNearestInt());
    inputSwitch->setBounds (toLocal (inputHit).toNearestInt());
    treadle->setBounds (toLocal (treadleHit).toNearestInt());
}

void PedalEqFace::setState (const State& newState)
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
        // Only what changed: a fader's column, a switch, an LED.
        for (int i = 0; i < numFaders; ++i)
            if (! juce::approximatelyEqual (old.db[(size_t) i], state.db[(size_t) i]) || old.pedal[(size_t) i] != state.pedal[(size_t) i])
                repaintFace (faderHit (i).expanded (3.0f, 6.0f));

        if (old.wide != state.wide)   repaintFace (qHit.expanded (3.0f));
        if (old.input != state.input) repaintFace (inputHit.expanded (3.0f));
        if (old.hot != state.hot)     repaintFace ({ 86.0f, -4.0f, 36.0f, 36.0f });
    }

    if (mode == Mode::interactive)
        for (auto& f : faders)
            f->updateTitle();
}

void PedalEqFace::setHighlightedFader (int index)
{
    if (index == highlighted)
        return;

    if (juce::isPositiveAndBelow (highlighted, numFaders))
        repaintFace (faderHit (highlighted).expanded (3.0f));

    highlighted = index;

    if (juce::isPositiveAndBelow (highlighted, numFaders))
        repaintFace (faderHit (highlighted).expanded (3.0f));
}

void PedalEqFace::repaintFace (juce::Rectangle<float> faceRect)
{
    repaint (toLocal (faceRect).getSmallestIntegerContainer().expanded (1));
}

juce::String PedalEqFace::faderName (int index)
{
    static const char* const names[] { "100 Hz", "200 Hz", "400 Hz", "800 Hz", "1.6 kHz", "3.2 kHz", "6.4 kHz", "Level" };
    return juce::isPositiveAndBelow (index, numFaders) ? juce::String (names[index]) : juce::String();
}

float PedalEqFace::catchValue (float db) noexcept
{
    return std::abs (db) <= g7::catchDb ? 0.0f : db;
}

float PedalEqFace::dragWithCatch (float startDb, float dragUpPx, float pxPerDb) noexcept
{
    // Along the travel, 0 dB is a stretch catchPx long: a drag crossing it
    // holds there for those pixels, then goes on where it left off.
    const auto half = g7::catchPx * 0.5f;
    const auto position = (startDb > 0.0f ? startDb * pxPerDb + half : startDb < 0.0f ? startDb * pxPerDb - half : 0.0f) + dragUpPx;

    if (std::abs (position) <= half)
        return 0.0f;

    return (position > 0.0f ? position - half : position + half) / pxPerDb;
}

float PedalEqFace::faceYForDb (float db) noexcept
{
    return g7::faderZeroY - juce::jlimit (-15.0f, 15.0f, db) / 15.0f * g7::faderHalfTravel;
}

float PedalEqFace::dbForFaceY (float y) noexcept
{
    return juce::jlimit (-15.0f, 15.0f, (g7::faderZeroY - y) / g7::faderHalfTravel * 15.0f);
}

juce::Component* PedalEqFace::getFader (int index) const
{
    return juce::isPositiveAndBelow (index, numFaders) && faders[(size_t) index] != nullptr ? faders[(size_t) index].get() : nullptr;
}

juce::Component* PedalEqFace::getQSwitch() const     { return qSwitch.get(); }
juce::Component* PedalEqFace::getInputSwitch() const { return inputSwitch.get(); }
juce::Component* PedalEqFace::getTreadle() const     { return treadle.get(); }

//==============================================================================
// The treadle's motion (README §8): pressed strip 0 -> -9 deg in 55 ms,
// ease-in; resting strip back in 160 ms, cubic-bezier(0.3, 1.6, 0.5, 1),
// which overshoots to +1.0 deg. Driven by a VBlankAttachment that exists only
// while it moves.
float PedalEqFace::cubicBezier (float x1, float y1, float x2, float y2, float x) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, x);

    // Solve x(t) = x for t (x is monotonic for x1, x2 in [0, 1]), then y(t).
    auto bez = [] (float a, float b, float t)
    {
        const auto u = 1.0f - t;
        return 3.0f * u * u * t * a + 3.0f * u * t * t * b + t * t * t;
    };

    float lo = 0.0f, hi = 1.0f, t = x;

    for (int i = 0; i < 40; ++i)
    {
        t = 0.5f * (lo + hi);
        (bez (x1, x2, t) < x ? lo : hi) = t;
    }

    return bez (y1, y2, t);
}

int PedalEqFace::frameForAngle (float degrees) noexcept
{
    return juce::jlimit (0, g7::treadleFrames - 1, juce::roundToInt ((g7::frameAngle0 - degrees) / -g7::frameAngleStep));
}

float PedalEqFace::getTreadleAngle() const noexcept { return motion.angle; }
bool PedalEqFace::isTreadleMoving() const noexcept  { return motion.moving; }
bool PedalEqFace::isTreadlePressed() const noexcept { return motion.pressed; }

double PedalEqFace::nowMs() const
{
    return testClockMs >= 0.0 ? testClockMs : juce::Time::getMillisecondCounterHiRes();
}

void PedalEqFace::advanceTreadleForTests (double ms)
{
    if (testClockMs < 0.0)
        testClockMs = juce::Time::getMillisecondCounterHiRes();   // from the real clock a key press started on

    testClockMs += ms;
    stepTreadle (testClockMs);
}

void PedalEqFace::holdTreadleForTests()
{
    if (testClockMs < 0.0)
        testClockMs = 0.0;

    pressTreadle();
}

void PedalEqFace::pressTreadle()
{
    motion.pressed = true;
    motion.fromAngle = motion.angle;
    motion.startMs = nowMs();
    startMoving();
    repaintFace (treadleHit.withTop (g7::frameTop).expanded (2.0f));
}

void PedalEqFace::releaseTreadle (bool toggle)
{
    motion.pressed = false;
    motion.releaseWhenDown = false;
    motion.fromAngle = motion.angle;
    motion.startMs = nowMs();
    startMoving();
    repaintFace (treadleHit.withTop (g7::frameTop).expanded (2.0f));

    if (toggle && onTreadleToggled != nullptr)
        onTreadleToggled();   // the owner may rebuild things: last
}

void PedalEqFace::startMoving()
{
    motion.moving = true;

    if (testClockMs < 0.0 && vblank.isEmpty())
        vblank = juce::VBlankAttachment (this, [this] (double) { stepTreadle (nowMs()); });
}

void PedalEqFace::stopMovingSoon()
{
    motion.moving = false;

    // Not from inside its own callback: let go of the attachment afterwards.
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PedalEqFace> (this)]
    {
        if (safe != nullptr && ! safe->motion.moving)
            safe->vblank = {};
    });
}

void PedalEqFace::stepTreadle (double now)
{
    if (! motion.moving)
        return;

    const auto elapsed = (float) (now - motion.startMs);
    const auto old = frameForAngle (motion.angle);

    if (motion.pressed)
    {
        const auto t = elapsed / (float) g7::pressDownMs;
        motion.angle = motion.fromAngle + (g7::pressedAngle - motion.fromAngle) * cubicBezier (0.42f, 0.0f, 1.0f, 1.0f, t);

        if (t >= 1.0f)
        {
            motion.angle = g7::pressedAngle;

            if (motion.releaseWhenDown)
            {
                releaseTreadle (true);   // a key: down, then up and toggle
                return;
            }

            stopMovingSoon();   // held down: stays at -9 until released
        }
    }
    else
    {
        const auto t = elapsed / (float) g7::releaseMs;
        motion.angle = motion.fromAngle * (1.0f - cubicBezier (0.3f, 1.6f, 0.5f, 1.0f, t));

        if (t >= 1.0f)
        {
            motion.angle = 0.0f;
            stopMovingSoon();
        }
    }

    if (frameForAngle (motion.angle) != old || ! motion.moving)
        repaintFace (treadleHit.withTop (g7::frameTop).expanded (2.0f));
}

//==============================================================================
void PedalEqFace::paintLayer (juce::Graphics& g, const juce::String& file, juce::Rectangle<float> faceRect, bool dimmable) const
{
    const auto isOff = dimmable && ! state.on;
    const auto full = isOff ? fxArt::off ("g7/" + file) : fxArt::get ("g7/" + file);

    if (full.isValid())
    {
        // Drawn small (the chain tile), from the art halved to just above the
        // size on screen, so the slots and print don't alias.
        const auto dest = toLocal (faceRect);
        const auto device = dest.getWidth() * (float) g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto image = fxArt::halved ("g7/" + file, fxArt::levelFor (full.getWidth(), device), isOff);
        g.setOpacity (1.0f);   // drawImage takes the current colour's opacity (the hover overlay's 6 %)
        g.drawImage (image, dest, juce::RectanglePlacement::stretchToFit);
    }
}

void PedalEqFace::paintFrame (juce::Graphics& g) const
{
    const juce::Rectangle<float> area { 0.0f, g7::frameTop, g7::faceW, g7::frameH };

    if (tileTreadle)
    {
        paintLayer (g, "geq_treadle_tile.png", area);
        return;
    }

    const auto strip = juce::String ("g7/") + (motion.pressed ? "geq_treadle_down_strip.png" : "geq_treadle_strip.png");
    const auto image = fxArt::frame (strip, frameForAngle (motion.angle), g7::treadleFrames, ! state.on);

    if (image.isValid())
    {
        g.setOpacity (1.0f);
        g.drawImage (image, toLocal (area), juce::RectanglePlacement::stretchToFit);
    }
}

void PedalEqFace::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    // Shadow (never dimmed), body, print.
    paintLayer (g, "geq_shadow.png", { -shadowMargin, -shadowMargin, g7::faceW + 2.0f * shadowMargin, g7::faceH + 2.0f * shadowMargin }, false);
    paintLayer (g, "geq_body.png", { 0.0f, 0.0f, g7::faceW, g7::faceH });
    paintLayer (g, "geq_print.png", { 0.0f, 0.0f, g7::faceW, g7::faceH });

    // Hover and drag: the column (or switch area) 6 % lighter, under the cap.
    if (mode == Mode::interactive && state.on)
    {
        g.setColour (juce::Colours::white.withAlpha (theme::state::hoverLighten));

        for (int i = 0; i < numFaders; ++i)
            if (faders[(size_t) i]->isMouseOverOrDragging() || faders[(size_t) i]->isDragging() || i == highlighted)
                g.fillRect (toLocal (faderHit (i)));

        for (auto* sw : { qSwitch.get(), inputSwitch.get() })
            if (sw->isMouseOver())
                g.fillRect (toLocal (sw->hit()));
    }

    // Switches: Q up Classic, down Wide; Input up Boost, mid Normal, down Pad.
    paintLayer (g, state.wide ? "geq_slide_down.png" : "geq_slide_up.png", { 15.0f, 9.0f, 9.0f, 15.0f });
    paintLayer (g, state.input == 2 ? "geq_slide_up.png" : state.input == 1 ? "geq_slide_mid.png" : "geq_slide_down.png",
                { 136.0f, 9.0f, 9.0f, 15.0f });

    // Caps: white, amber for Level, blue on an expression pedal.
    for (int i = 0; i < numFaders; ++i)
    {
        const auto x = g7::faderX0 + g7::faderDx * (float) i;
        const auto y = faceYForDb (state.db[(size_t) i]);
        const auto file = state.pedal[(size_t) i] > 0 ? "geq_cap_blue.png" : (i == numFaders - 1 ? "geq_cap_amber.png" : "geq_cap_white.png");
        paintLayer (g, file, { x - g7::capW * 0.5f, y - g7::capH * 0.5f, g7::capW, g7::capH });
    }

    // LEDs: power (on), HOT (on and clipping).
    paintLayer (g, state.on ? "geq_led_red_on.png" : "geq_led_red_off.png",
                { g7::powerLedX - g7::powerLedImage * 0.5f, g7::powerLedY - g7::powerLedImage * 0.5f, g7::powerLedImage, g7::powerLedImage });
    paintLayer (g, state.on && state.hot ? "geq_led_amber_on.png" : "geq_led_amber_off.png",
                { g7::hotLedX - g7::hotLedImage * 0.5f, g7::hotLedY - g7::hotLedImage * 0.5f, g7::hotLedImage, g7::hotLedImage });

    paintFrame (g);
    paintFocus (g);
}

void PedalEqFace::paintFocus (juce::Graphics& g) const
{
    if (mode != Mode::interactive)
        return;

    g.setColour (juce::Colour (theme::colour::accent));

    // Faders: 2 face px, 1 px out (they scale with the face). A fader has the
    // keys only when it was clicked or tabbed to, so its ring shows either way:
    // it says where the arrows go.
    for (int i = 0; i < numFaders; ++i)
        if (faders[(size_t) i]->hasKeyboardFocus (false))
            g.drawRect (toLocal (faderHit (i).expanded (2.0f)), 2.0f * scale);

    if (! theme::focusRings::visible())
        return;

    if (treadle->hasKeyboardFocus (false))
        g.drawRoundedRectangle (toLocal (treadlePlate.expanded (2.0f)), (treadlePlateRadius + 2.0f) * scale, 2.0f * scale);

    // The switches' small hit areas: a 2 px ring 1 px out, on screen.
    for (auto* sw : { qSwitch.get(), inputSwitch.get() })
        if (sw->hasKeyboardFocus (false))
            g.drawRoundedRectangle (toLocal (sw->hit()).expanded (2.0f), 3.0f, 2.0f);
}

} // namespace encore::kit
