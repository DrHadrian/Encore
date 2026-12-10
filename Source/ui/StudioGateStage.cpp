// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/StudioGateStage.h"

#include "ui/StudioGateRack.h"

#include "ui/PedalGateStage.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreLookAndFeel.h"
#include "ui/theme/Paint.h"

namespace encore
{

namespace gate = theme::fx::gate;
using theme::type::Style;
using theme::type::Weight;

namespace
{
    // Board X4Edit: padding 8 12 12, gaps 8; the mode row's controls 24 / 22 / 18 high.
    constexpr int padTop = 8, padX = 12, padBottom = 12, gap = 8;
    constexpr int rowH = 24, fieldH = 22, smallH = 18;
    constexpr int keyMinW = 118, filterW = 64, timeW = 52;
    constexpr int sideW = 185;                    // the transfer and GR panel, with its 1 px left line
    constexpr int groupPadY = 8, groupPadX = 12;  // the knob row's group
    constexpr int knobGap = 4, rightColGap = 6, helpMaxW = 170;
    constexpr float helpLine = 14.85f;            // 11 px, line height 1.35

    constexpr Style labelStyle  { 11.5f, Weight::regular };                 // "Key", "Detector", "Stereo"
    constexpr Style helpStyle   { 11.0f, Weight::regular };
    constexpr Style thStyle     { 9.5f, Weight::bold, 0.06f, true };        // TRANSFER, GR
    constexpr Style captionNum  { 10.0f, Weight::regular, 0.0f, false, true };
    constexpr Style grNum       { 10.5f, Weight::regular, 0.0f, false, true };

    constexpr juce::uint32 wellFill = 0xff0E0E10, wellBorder = 0xff050506, groupFill = 0xff29292D, groupBorder = 0xff0A0A0B;
    constexpr juce::uint32 divider = 0xff3A3A3F, labelInk = 0xffA3A3AA, helpInk = 0xff9A9AA1, thInk = 0xff8C8C93;
    constexpr juce::uint32 grTrack = 0xff1A1A1E, sideLine = 0xff1F1F24, textInk = 0xffE8E8EB;
    constexpr float greyed = 0.45f;   // the row's controls (README §1: 40 % for knobs, the board's 0.45 here)

    const juce::String& dot()
    {
        static const juce::String text (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        return text;
    }

    const juce::String& minus()
    {
        static const juce::String text (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
        return text;
    }

    const char* const knobIds[] = { "threshold", "range", "ratio", "attack", "hold", "release", "hysteresis", "detectorTime" };
    const char* const knobLabels[] = { "THRESH", "RANGE", "RATIO", "ATTACK", "HOLD", "RELEASE", "HYST", "DET TIME" };

    juce::String hysteresisTip()
    {
        return "Hysteresis: how far below the threshold the level must fall before the gate closes (or a ducker lets go)";
    }

    int textW (const Style& s, const juce::String& t) { return juce::roundToInt (std::ceil (theme::textWidth (theme::font (s), t))); }

    /** Segment widths: each its text + 9 px each side, rounded as the board lays them out (fractional, summed). */
    std::vector<int> segmentWidths (const juce::StringArray& labels)
    {
        std::vector<int> widths;
        float x = 0.0f;

        for (const auto& label : labels)
        {
            const auto next = x + theme::textWidth (theme::font (theme::type::buttonCompact), label) + 18.0f;
            widths.push_back (juce::roundToInt (next) - juce::roundToInt (x));
            x = next;
        }

        return widths;
    }

    void greyOut (juce::Component& c, bool isGreyed) { c.setAlpha (isGreyed ? greyed : 1.0f); }

    /** A segmented control's width: each segment its text + 9 px each side, and the 1 px frame. */
    int segmentWidth (kit::SegmentedControl& s)
    {
        juce::StringArray labels;

        for (int i = 0; i < s.getNumSegments(); ++i)
            labels.add (s.getSegmentButton (i)->getButtonText());

        auto w = 2;

        for (const auto x : segmentWidths (labels))
            w += x;

        return w;
    }
}

//==============================================================================
/** The well (X4Edit's "well"): its background and inset shadow, the history, the transfer and GR
    panel. Off, the whole well is at 45 % (the board's opacity on it). */
class StudioGateStage::Well final : public juce::Component
{
public:
    explicit Well (StudioGateStage& s) : stage (s) { setInterceptsMouseClicks (false, true); }

    void paint (juce::Graphics& g) override
    {
        using theme::paint::text;
        const auto w = getLocalBounds().toFloat();
        g.setColour (juce::Colour (wellFill));
        g.fillRoundedRectangle (w, 6.0f);
        {
            // Its inset shadow (0 2 px, blur 6, black 70 %): the shadow of everything outside it.
            juce::Graphics::ScopedSaveState save (g);
            juce::Path inside, outside;
            inside.addRoundedRectangle (w, 6.0f);
            g.reduceClipRegion (inside);
            outside.addRectangle (w.expanded (12.0f));
            outside.addRoundedRectangle (w, 6.0f);
            outside.setUsingNonZeroWinding (false);
            juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 6, { 0, 2 }).drawForPath (g, outside);
        }
        g.setColour (juce::Colour (wellBorder));
        g.drawRoundedRectangle (w.reduced (0.5f), 6.0f, 1.0f);

        // The transfer and GR panel.
        const auto at = [this] (juce::Rectangle<int> r) { return (r - getPosition()).toFloat(); };
        g.setColour (juce::Colour (sideLine));
        g.fillRect (at (stage.side.withWidth (1)));
        text (g, "TRANSFER", at (stage.transferLabel), thStyle, thInk, juce::Justification::centred);
        text (g, juce::String (juce::CharPointer_UTF8 ("in \xe2\x86\x92 out, \xe2\x88\x92" "90\xe2\x80\xa6" "0 dB")), at (stage.transferCaption), captionNum,
              0xffA3A3AA, juce::Justification::centred);
        text (g, "GR", at (stage.grLabel), thStyle, thInk);
        const auto bar = at (stage.grBar);
        g.setColour (juce::Colour (grTrack));
        g.fillRoundedRectangle (bar, 2.0f);

        if (stage.grDb > 0.0f)
        {
            const auto lit = bar.withTrimmedLeft (bar.getWidth() * (1.0f - juce::jmin (90.0f, stage.grDb) / 90.0f));
            g.setGradientFill (juce::ColourGradient (juce::Colour (gate::colour::grMeterTop), lit.getRight(), 0.0f,
                                                     juce::Colour (gate::colour::grMeterBottom), lit.getX(), 0.0f, false));
            g.fillRoundedRectangle (lit, 2.0f);
        }

        text (g, stage.grText, at (stage.grValue), grNum, textInk, juce::Justification::centredRight);
    }

private:
    StudioGateStage& stage;
};

//==============================================================================
juce::String StudioGateStage::valueText (const Parameter& p, float value)
{
    return p.toText (value).replace ("-", minus());
}

juce::String StudioGateStage::modeHelp (int mode)
{
    switch (mode)
    {
        case 1:  return "Quiet parts get quieter by the Ratio, down to Range.";
        case 2:  return "Turns down while the key is loud.";
        case 3:  return "Adapts by itself, like the Pedal Gate: the threshold follows the noise floor, the release follows the note.";
        default: return "Below the threshold it turns down by Range.";
    }
}

StudioGateStage::StudioGateStage (StudioGateBlock& b) : block (b)
{
    setInterceptsMouseClicks (false, true);

    // The mode keys, the Smart curve pair, Detector and Stereo: 11 px segments.
    const auto segments = [this] (kit::SegmentedControl& s, const juce::StringArray& labels, const juce::StringArray& tips)
    {
        s.setSegments (labels);
        s.setTooltips (tips);
        for (int i = 0; i < labels.size(); ++i)
            s.getSegmentButton (i)->getProperties().set ("encoreCompact", true);

        s.setSegmentWidths (segmentWidths (labels));
        addAndMakeVisible (s);
    };

    segments (modeKeys, { "Gate", "Expander", "Ducker", "Smart" },
              { "Below the threshold it turns down by Range", "Quiet parts get quieter by the Ratio, down to Range",
                "Turns down while the key is loud",
                "Adapts by itself, like the Pedal Gate: the threshold follows the noise floor, the release follows the note" });
    modeKeys.setTitle ("Mode");
    modeKeys.onClick = [this] (int i) { setParameter ("mode", (float) i); };

    segments (smartCurve, { "Gate", "Expander" },
              { "How Smart turns the noise down: Gate mutes by Range, Expander turns it down by the Ratio",
                "How Smart turns the noise down: Gate mutes by Range, Expander turns it down by the Ratio" });
    smartCurve.setTitle ("Smart curve");
    smartCurve.onClick = [this] (int i) { setParameter ("smartCurve", (float) i); };

    segments (detector, { "Peak", "RMS" }, { "Fast: follows every peak", "Smoother: follows loudness" });
    detector.setTitle ("Detector");
    detector.onClick = [this] (int i)
    {
        if (whyNot ("detector").isEmpty())
            setParameter ("detector", (float) i);
    };

    segments (stereo, { "Linked", "Independent" }, { {}, {} });
    stereo.setTitle ("Stereo link");
    stereo.onClick = [this] (int i) { setParameter ("stereoLink", (float) i); };

    // Key ▾: the owner's menu (mouse only).
    theme::setVariant (keyButton, theme::Variant::popup);
    keyButton.setWantsKeyboardFocus (false);
    keyButton.setMouseClickGrabsKeyboardFocus (false);
    keyButton.setTriggeredOnMouseDown (true);
    keyButton.setTitle ("Key");
    keyButton.onClick = [this]
    {
        if (whyNot ("key").isEmpty() && onKeyMenu != nullptr)
            onKeyMenu (keyButton);
    };
    addAndMakeVisible (keyButton);

    // The key filter and the look-ahead time: drag or type.
    const auto field = [this] (kit::DragField& f, const juce::String& id, const juce::String& prefix, const juce::String& name, const juce::String& tip)
    {
        f.setPrefix (prefix);
        f.setAccessibleName (name);
        f.setLiveTooltip (tip);
        f.onChange = [this, id] (float proportion) { setProportion (id, proportion); };
        f.onTyped = [this, id] (const juce::String& typed)
        {
            if (auto* p = block.findParameter (id))
            {
                // "Off" types the end of the range; a number is the value in the field's unit (Hz, kHz, ms).
                const auto t = typed.trim().toLowerCase();
                auto v = t == "off" ? (id == "keyLp" ? p->getSpec().range.end : p->getSpec().range.start)
                                    : t.getFloatValue() * (t.endsWith ("khz") || t.endsWith ("k") ? 1000.0f : 1.0f);
                setParameter (id, p->getSpec().range.snapToLegalValue (juce::jlimit (p->getSpec().range.start, p->getSpec().range.end, v)));
            }
        };
        addAndMakeVisible (f);
    };

    field (keyHp, "keyHp", "HP ", "Key high-pass",
           "Key high-pass: what the detector hears. Drag up or down, or type; the bottom of the range reads Off");
    field (keyLp, "keyLp", "LP ", "Key low-pass",
           "Key low-pass: what the detector hears. Drag up or down, or type; the top of the range reads Off");
    field (lookAheadTime, "lookaheadTime", {}, "Look-ahead time", "Look-ahead time, 0.5 to 5 ms: drag up or down, or type");
    lookAheadTime.setRightAligned (true);

    // Listen: held (pointer down to up); Edit only, not saved.
    theme::setVariant (listenButton, theme::Variant::small);
    listenButton.setButtonText ("Listen");
    listenButton.setWantsKeyboardFocus (false);
    listenButton.setMouseClickGrabsKeyboardFocus (false);
    listenButton.onStateChange = [this]
    {
        const auto down = listenButton.isDown() && whyNot ("listen").isEmpty();

        if (down != listening)
        {
            setListening (down);
            listenButton.setToggleState (listening, juce::dontSendNotification);
        }
    };
    addAndMakeVisible (listenButton);

    theme::setVariant (lookAheadButton, theme::Variant::small);
    lookAheadButton.setButtonText ("Look-ahead");
    lookAheadButton.setWantsKeyboardFocus (false);
    lookAheadButton.setMouseClickGrabsKeyboardFocus (false);
    lookAheadButton.onClick = [this]
    {
        if (whyNot ("la").isEmpty())
            setParameter ("lookahead", parameterValue ("lookahead") >= 0.5f ? 0.0f : 1.0f);
    };
    addAndMakeVisible (lookAheadButton);

    // The well: the display (its threshold line drags) and the transfer curve.
    wellView = std::make_unique<Well> (*this);
    addAndMakeVisible (*wellView);
    display.setGate (&block);
    display.onThresholdChanged = [this] (float db)
    {
        if (whyNot ("thr").isNotEmpty())
            return;

        if (modeIndex() == (int) StudioGateBlock::Mode::smart)
            setParameter ("smartOffset", db - block.getLearnedFloorDb());
        else
            setParameter ("threshold", db);
    };
    display.onThresholdDragging = [this] (bool active)
    {
        draggingLine = active;
        updateDisplay();
    };
    wellView->addAndMakeVisible (display);
    wellView->addAndMakeVisible (transfer);

    // The knob row.
    for (int i = 0; i < numKnobs; ++i)
    {
        auto& k = knobs[(size_t) i];
        k.onChange = [this, i] (float proportion) { setProportion (knobParameter (i), proportion); };
        k.onDragging = [this, i] (bool dragging)
        {
            turningKnob = dragging ? i : -1;
            updateDisplay();
        };
        k.onReset = [this, i]
        {
            if (auto* p = block.findParameter (knobParameter (i)))
                setParameter (p->getSpec().id, p->getSpec().defaultValue);
        };
        k.onMenu = [this, i] (juce::Component& target)
        {
            if (onExpressionMenu != nullptr && ! knobs[(size_t) i].isGreyed())
                onExpressionMenu (knobParameter (i), target);
        };
        addAndMakeVisible (k);
    }

    // The Rack look: built now, shown when picked (it shares this stage's parameters and words).
    rack = std::make_unique<Rack> (*this);
    addChildComponent (*rack);

    refresh();
}

void StudioGateStage::setListening (bool shouldListen)
{
    if (shouldListen != listening)
    {
        listening = shouldListen;
        block.setKeyListen (listening);
        updateDisplay();
    }
}

void StudioGateStage::setLookAheadOverLimit (bool over)
{
    if (over != lookAheadOverLimit)
    {
        lookAheadOverLimit = over;
        refresh();
    }
}

void StudioGateStage::setLook (Look newLook)
{
    if (newLook == look)
        return;

    look = newLook;
    const auto isDisplay = look == Look::display;

    for (juce::Component* c : { (juce::Component*) &modeKeys, (juce::Component*) &detector, (juce::Component*) &stereo, (juce::Component*) &keyButton,
                                (juce::Component*) &keyHp, (juce::Component*) &keyLp, (juce::Component*) &listenButton,
                                (juce::Component*) &lookAheadButton, (juce::Component*) &lookAheadTime, (juce::Component*) wellView.get() })
        c->setVisible (isDisplay);

    for (auto& k : knobs)
        k.setVisible (isDisplay);

    smartCurve.setVisible (isDisplay && modeIndex() == (int) StudioGateBlock::Mode::smart);
    rack->setVisible (! isDisplay);

    // One display on screen at a time: the other gives up its feed.
    display.setGate (isDisplay ? &block : nullptr);
    rack->setDisplayActive (! isDisplay);
    resized();
    refresh();
    repaint();
}

StudioGateStage::~StudioGateStage()
{
    rack.reset();

    if (listening)
        block.setKeyListen (false);   // Listen is held: never left on
}

juce::String StudioGateStage::knobParameter (int index) const
{
    if (index == 0 && modeIndex() == (int) StudioGateBlock::Mode::smart)
        return "smartOffset";

    return knobIds[juce::jlimit (0, numKnobs - 1, index)];
}

float StudioGateStage::parameterValue (const juce::String& id) const
{
    auto* p = const_cast<StudioGateBlock&> (block).findParameter (id);
    return p != nullptr ? p->getValue() : 0.0f;
}

int StudioGateStage::modeIndex() const
{
    return juce::roundToInt (parameterValue ("mode"));
}

bool StudioGateStage::isFollowing() const
{
    // Linked: following its leader, or on its own while the leader is off (the board keeps the follower's look then).
    const auto state = block.getLinkState();
    return state == GateBlock::LinkState::following || state == GateBlock::LinkState::leaderOff;
}

juce::String StudioGateStage::whyNot (const juce::String& control) const
{
    const auto mode = modeIndex();
    const auto smartExpander = mode == (int) StudioGateBlock::Mode::smart && parameterValue ("smartCurve") >= 0.5f;

    if (isFollowing())
    {
        const auto leader = getLeaderName != nullptr && getLeaderName().isNotEmpty() ? getLeaderName() : juce::String ("the leader");

        if (control == "la" || control == "laTime")
            return "While this gate follows " + leader + " it uses the leader's timing: its own look-ahead is off";

        if (control == "thr")
            return "Threshold comes from " + leader + " while this gate follows it";

        if (control == "hyst" || control == "dt" || control == "detector" || control == "key" || control == "filter" || control == "listen")
            return "The detector is " + leader + "'s while this gate follows it";
    }

    if (control == "ratio" && ! (mode == (int) StudioGateBlock::Mode::expander || smartExpander))
        return mode == (int) StudioGateBlock::Mode::smart ? "Ratio is used when the Smart curve is Expander" : "Ratio is used in Expander mode";

    // Hysteresis is used in every mode (U2 correction 2): greyed only on a follower, above.
    if (control == "laTime" && parameterValue ("lookahead") < 0.5f)
        return "Switch Look-ahead on first";

    return {};
}

void StudioGateStage::setParameter (const juce::String& id, float value)
{
    if (auto* p = block.findParameter (id))
    {
        if (juce::approximatelyEqual (p->getValue(), value))
            return;

        p->setValue (value);
        refresh();

        if (onEdited != nullptr)
            onEdited();
    }
}

void StudioGateStage::setProportion (const juce::String& id, float proportion)
{
    if (auto* p = block.findParameter (id))
    {
        const auto& range = p->getSpec().range;
        setParameter (id, range.snapToLegalValue (range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, proportion))));
    }
}

float StudioGateStage::thresholdDb() const
{
    if (isFollowing() && getLeader != nullptr)
        if (const auto* leader = getLeader())
        {
            if (dynamic_cast<const PedalGateBlock*> (leader) != nullptr)
                return leader->getLearnedFloorDb() + PedalGateBlock::offsetDbFor (const_cast<GateBlock*> (leader)->findParameter ("threshold")->getValue());

            auto* l = const_cast<GateBlock*> (leader);
            const auto leaderSmart = l->findParameter ("mode") != nullptr && juce::roundToInt (l->findParameter ("mode")->getValue()) == (int) StudioGateBlock::Mode::smart;
            return leaderSmart ? leader->getLearnedFloorDb() + l->findParameter ("smartOffset")->getValue() : l->findParameter ("threshold")->getValue();
        }

    if (modeIndex() == (int) StudioGateBlock::Mode::smart)
        return block.getLearnedFloorDb() + parameterValue ("smartOffset");

    return parameterValue ("threshold");
}

//==============================================================================
void StudioGateStage::updateControls()
{
    const auto mode = modeIndex();
    const auto smart = mode == (int) StudioGateBlock::Mode::smart;

    modeKeys.setSelected (mode);
    smartCurve.setVisible (smart && look == Look::display);
    smartCurve.setSelected (parameterValue ("smartCurve") >= 0.5f ? 1 : 0);
    detector.setSelected (parameterValue ("detector") >= 0.5f ? 1 : 0);
    stereo.setSelected (parameterValue ("stereoLink") >= 0.5f ? 1 : 0);

    // Detector: greyed on a follower, its reason on the group (README §5).
    const auto detWhy = whyNot ("detector");
    greyOut (detector, detWhy.isNotEmpty());
    detector.setTooltips (detWhy.isNotEmpty() ? juce::StringArray { detWhy, detWhy } : juce::StringArray { "Fast: follows every peak", "Smoother: follows loudness" });

    // Key ▾: its name (the owner's), amber when the input isn't on this computer.
    const auto keyWhy = whyNot ("key");
    const auto keyName = isFollowing() && getLeaderName != nullptr ? "From " + getLeaderName()
                       : getKeyName != nullptr ? getKeyName()
                       : juce::String (parameterValue ("key") >= 0.5f ? "Guitar" : "Input");
    keyButton.setButtonText (keyName);
    keyButton.setColour (juce::TextButton::textColourOffId,
                         juce::Colour (block.getKeyState() == GateBlock::KeyState::inputNotHere ? 0xffFFD27Au : textInk));
    keyButton.setTooltip (keyWhy.isNotEmpty() ? keyWhy
                          : block.getKeyInfo().isNotEmpty() ? block.getKeyInfo()
                          : "What the gate listens to: its own input, the clean guitar, another input of the interface, or a block earlier in the chain");
    greyOut (keyButton, keyWhy.isNotEmpty());

    const auto filterWhy = whyNot ("filter");

    for (auto [f, id] : { std::pair<kit::DragField*, const char*> { &keyHp, "keyHp" }, { &keyLp, "keyLp" } })
        if (auto* p = block.findParameter (id))
        {
            f->setValue (p->getSpec().range.convertTo0to1 (p->getValue()), valueText (*p, p->getValue()));
            f->setGreyed (filterWhy.isNotEmpty(), filterWhy);
        }

    const auto listenWhy = whyNot ("listen");
    listenButton.setTooltip (listenWhy.isNotEmpty() ? listenWhy : "Hold to hear what the detector hears (Edit only, not saved)");
    greyOut (listenButton, listenWhy.isNotEmpty());

    const auto laWhy = whyNot ("la");
    const auto laOn = parameterValue ("lookahead") >= 0.5f && ! isFollowing();
    lookAheadButton.setToggleState (laOn, juce::dontSendNotification);
    lookAheadButton.setTooltip (laWhy.isNotEmpty() ? laWhy : "Opens just before the attack; adds this much latency");
    greyOut (lookAheadButton, laWhy.isNotEmpty());

    if (auto* p = block.findParameter ("lookaheadTime"))
    {
        lookAheadTime.setValue (p->getSpec().range.convertTo0to1 (p->getValue()), valueText (*p, p->getValue()));
        const auto why = whyNot ("laTime");
        lookAheadTime.setGreyed (why.isNotEmpty(), why);
    }

    // The knob row.
    for (int i = 0; i < numKnobs; ++i)
    {
        auto& k = knobs[(size_t) i];
        const auto id = knobParameter (i);
        auto* p = block.findParameter (id);

        if (p == nullptr)
            continue;

        const auto& range = p->getSpec().range;
        const auto linearDb = p->getSpec().unit == "dB" && juce::approximatelyEqual (range.skew, 1.0f);
        const auto length = range.end - range.start;
        k.setKeySteps (linearDb ? 0.5f / length : 0.01f, linearDb ? 0.1f / length : 0.002f);

        const auto control = i == 0 ? juce::String ("thr") : juce::String (knobIds[i]) == "ratio" ? juce::String ("ratio")
                           : juce::String (knobIds[i]) == "hysteresis" ? juce::String ("hyst")
                           : juce::String (knobIds[i]) == "detectorTime" ? juce::String ("dt") : juce::String();
        const auto why = control.isNotEmpty() ? whyNot (control) : juce::String();

        // A follower's THRESH shows the leader's threshold.
        if (i == 0 && isFollowing())
        {
            const auto db = thresholdDb();
            auto* thr = block.findParameter ("threshold");
            k.setValue (thr->getSpec().range.convertTo0to1 (juce::jlimit (-90.0f, 0.0f, db)), juce::String (db, 1).replace ("-", minus()) + " dB");
        }
        else
        {
            k.setValue (range.convertTo0to1 (p->getValue()), valueText (*p, p->getValue()));
        }

        k.setLabel (knobLabels[i], p->getSpec().name);
        k.setLiveTooltip ((i == 6 ? hysteresisTip() : p->getSpec().name)
                          + dot() + "drag up or down, double-click resets" + dot()
                          + juce::String (juce::CharPointer_UTF8 ("after a click \xe2\x86\x91 \xe2\x86\x93, Shift for fine steps. "))
                          + "Right-click to assign an expression pedal");
        k.setGreyed (why.isNotEmpty(), why);
        k.setOnPedal (getExpressionPedal != nullptr && getExpressionPedal (id) > 0);
    }

    // The mode's help under Stereo.
    const auto help = modeHelp (mode);

    if (help != helpText)
    {
        helpText = help;
        resized();
        repaint (group);
    }
}

void StudioGateStage::updateDisplay()
{
    const auto mode = modeIndex();
    const auto smart = mode == (int) StudioGateBlock::Mode::smart;
    const auto smartExpander = smart && parameterValue ("smartCurve") >= 0.5f;
    const auto following = isFollowing();
    const auto leaderName = getLeaderName != nullptr ? getLeaderName() : juce::String();
    const auto threshold = thresholdDb();
    const auto floor = block.getLearnedFloorDb();
    const auto hysteresis = parameterValue ("hysteresis");
    const auto gateCurve = mode == (int) StudioGateBlock::Mode::gate || (smart && ! smartExpander);

    GateDisplay::Lines lines;
    lines.thresholdDb = threshold;
    lines.thresholdText = "Threshold " + PedalGateStage::dbText (threshold)
                          + (following && leaderName.isNotEmpty() ? dot() + "from " + leaderName
                             : smart ? " (floor " + PedalGateStage::dbText (floor) + " + " + juce::String (juce::roundToInt (threshold - floor)) + ")"
                                     : juce::String());

    if (gateCurve)
    {
        lines.closeDb = threshold - hysteresis;
        lines.closeText = "Closes below " + PedalGateStage::dbText (threshold - hysteresis);
    }

    if (smart && ! following)
        lines.floorDb = floor;

    // The key trace: only when the key isn't the gate's own input (and is in use).
    lines.showKey = following || (juce::roundToInt (parameterValue ("key")) != (int) StudioGateBlock::Key::input
                                  && block.getKeyState() == GateBlock::KeyState::inUse);
    display.setLines (lines);
    display.setOn (true);   // off: the whole well is at 45 % (below), not the display alone

    if (rack != nullptr)
        rack->getDisplay().setLines (lines);
    wellView->setAlpha (block.isEnabled() ? 1.0f : greyed);

    // The chip: Listening (blue), Learning frozen (blue, Smart), or the key's info (amber).
    if (listening)
        display.setChip ("Listening to the key" + dot() + keyButton.getButtonText(), false);
    else if (block.isLearningFrozen() && smart && ! following)
        display.setChip ("Learning frozen" + dot() + "tuner open", false,
                         "Learning freezes while the tuner is open, so tuning notes aren't taken for noise");
    else if (block.getKeyInfo().isNotEmpty() && ! following)
        display.setChip (block.getKeyInfo(), true);
    else
        display.setChip ({}, false);

    const auto readout = draggingLine ? "Threshold " + PedalGateStage::dbText (threshold)
                                            + (smart ? dot() + juce::String (juce::roundToInt (threshold - floor)) + " dB above the noise floor" : juce::String())
                                      : juce::String();
    display.setReadout (readout);

    if (rack != nullptr)
    {
        // The rack's screen shows the same chip and readout.
        auto& rd = rack->getDisplay();
        rd.setReadout (readout);

        if (listening)
            rd.setChip ("Listening to the key" + dot() + keyButton.getButtonText(), false);
        else if (block.isLearningFrozen() && smart && ! following)
            rd.setChip ("Learning frozen" + dot() + "tuner open", false, "Learning freezes while the tuner is open, so tuning notes aren't taken for noise");
        else if (block.getKeyInfo().isNotEmpty() && ! following)
            rd.setChip (block.getKeyInfo(), true);
        else
            rd.setChip ({}, false);
    }

    // The transfer curve, from the engine's own maths.
    GateTransfer::Curve curve;
    curve.mode = mode == (int) StudioGateBlock::Mode::expander || smartExpander ? dsp::GateMode::expander
               : mode == (int) StudioGateBlock::Mode::ducker ? dsp::GateMode::ducker : dsp::GateMode::gate;
    curve.thresholdDb = threshold;
    curve.rangeDb = parameterValue ("range");
    curve.ratio = parameterValue ("ratio");
    curve.hysteresisDb = hysteresis;
    curve.modeName = modeKeys.getSegmentButton (juce::jlimit (0, 3, mode))->getButtonText();
    transfer.setCurve (curve);
}

void StudioGateStage::refresh()
{
    updateControls();
    updateDisplay();
    display.refresh();

    if (look == Look::rack)
    {
        rack->update();
        rack->getDisplay().refresh();
    }

    // The GR meter (live, on the UI timer).
    const auto gr = block.isEnabled() ? juce::jlimit (0.0f, 90.0f, block.getGainReductionDb()) : 0.0f;
    const auto text = gr < 0.5f ? juce::String ("0 dB") : PedalGateStage::dbText (-gr);

    if (text != grText || std::abs (gr - grDb) > 0.25f)
    {
        grText = text;
        grDb = gr;
        wellView->repaint();
    }
}

//==============================================================================
void StudioGateStage::layoutRow (juce::Rectangle<int> area, int& bottom)
{
    // The controls in order, wrapping to a second line where they don't fit (Look-ahead first).
    struct Item { juce::Component* c; int w, h; juce::Rectangle<int>* box = nullptr; };
    const auto smart = smartCurve.isVisible();
    const auto keyW = juce::jmax (keyMinW, textW (theme::type::bodySmall, keyButton.getButtonText()) + 33);
    std::vector<Item> items;
    items.push_back ({ &modeKeys, segmentWidth (modeKeys), rowH });

    if (smart)
        items.push_back ({ &smartCurve, segmentWidth (smartCurve), rowH });

    items.push_back ({ nullptr, 1, 18, &dividerRow1 });
    items.push_back ({ nullptr, textW (labelStyle, "Key"), 14, &keyLabel });
    items.push_back ({ &keyButton, keyW, fieldH });
    items.push_back ({ &keyHp, filterW, fieldH });
    items.push_back ({ &keyLp, filterW, fieldH });
    items.push_back ({ &listenButton, listenButton.getBestWidthForHeight (smallH), smallH });
    items.push_back ({ nullptr, 1, 18, &dividerRow2 });
    items.push_back ({ &lookAheadButton, lookAheadButton.getBestWidthForHeight (smallH), smallH });
    items.push_back ({ &lookAheadTime, timeW, fieldH });

    // Lines as flex-wrap makes them: each as tall as its tallest item, the items centred in it.
    std::vector<std::vector<std::pair<Item, int>>> lines (1);
    auto x = area.getX();

    for (auto& item : items)
    {
        // Look-ahead and its time stay together on the next line.
        const auto need = item.c == &lookAheadButton ? item.w + gap + timeW : item.w;

        if (x > area.getX() && x + need > area.getRight())
        {
            lines.emplace_back();
            x = area.getX();
        }

        lines.back().push_back ({ item, x });
        x += item.w + gap;
    }

    auto y = area.getY();

    for (const auto& line : lines)
    {
        auto lineH = 0;

        for (const auto& [item, ix] : line)
            lineH = juce::jmax (lineH, item.h);

        for (const auto& [item, ix] : line)
        {
            const juce::Rectangle<int> r (ix, y + (lineH - item.h) / 2, item.w, item.h);

            if (item.c != nullptr)
                item.c->setBounds (r);
            else if (item.box != nullptr)
                *item.box = r;
        }

        y += lineH + gap;
    }

    bottom = y - gap;
}

void StudioGateStage::resized()
{
    if (rack != nullptr)
        rack->setBounds (getLocalBounds());

    if (look == Look::rack)
        return;

    const auto area = getLocalBounds().withTrimmedTop (padTop).withTrimmedBottom (padBottom).reduced (padX, 0);
    auto rowBottom = area.getY();
    layoutRow (area, rowBottom);

    // The knob row's group: knobs (66 each, shrinking in a narrow stage), a line, Detector and Stereo.
    helpShown = getHeight() >= 420;   // the board hides it in the 720 px window
    const auto rightW = juce::jmax (textW (labelStyle, "Detector"), juce::jmax (segmentWidth (stereo), segmentWidth (detector), helpShown ? helpMaxW : 0));
    const auto helpFont = theme::font (helpStyle);
    juce::AttributedString help;
    help.append (helpText, helpFont, juce::Colour (helpInk));
    juce::TextLayout helpLayout;
    helpLayout.createLayout (help, (float) helpMaxW);
    const auto helpH = helpShown ? juce::roundToInt ((float) helpLayout.getNumLines() * helpLine) : 0;
    const auto rightH = 4 + 14 + rightColGap + rowH + rightColGap + 14 + rightColGap + rowH + (helpShown ? rightColGap + helpH : 0);
    const auto contentH = juce::jmax (kit::TickKnob::height - kit::TickKnob::knobTop, rightH);
    const auto groupH = contentH + 2 * groupPadY + 2;

    group = juce::Rectangle<int> (area.getX(), area.getBottom() - groupH, area.getWidth(), groupH);
    well = juce::Rectangle<int>::leftTopRightBottom (area.getX(), rowBottom + gap, area.getRight(), group.getY() - gap);

    if (well.getHeight() < gate::x4DisplayMinH)
        well.setHeight (gate::x4DisplayMinH);

    // The well: the history, then the transfer and GR panel.
    const auto inner = well.reduced (1);
    side = inner.withTrimmedLeft (inner.getWidth() - sideW);
    history = inner.withTrimmedRight (sideW);
    wellView->setBounds (well);
    display.setBounds (history - well.getPosition());

    const auto panel = side.withTrimmedLeft (1).reduced (8, 0).withTrimmedTop (8).withTrimmedBottom (6);
    transferLabel = panel.withHeight (11);
    const auto transferBox = juce::Rectangle<int> (gate::x4TransferSize + 2, gate::x4TransferSize + 2)
                                 .withCentre ({ panel.getCentreX(), 0 }).withY (transferLabel.getBottom() + 6);
    transfer.setBounds (transferBox - well.getPosition());
    transferCaption = panel.withY (transferBox.getBottom() + 6).withHeight (12);
    const auto grRow = panel.withTrimmedTop (panel.getHeight() - 13);
    grLabel = grRow.withWidth (textW (thStyle, "GR") + 1);
    grValue = grRow.withTrimmedLeft (grRow.getWidth() - 52);
    grBar = juce::Rectangle<int>::leftTopRightBottom (grLabel.getRight() + 6, grRow.getCentreY() - 4, grValue.getX() - 6, grRow.getCentreY() + 4);

    // The knobs (66 each; narrower when the stage is), the line (8 px each side), the right column after it.
    const auto groupInner = group.reduced (1).reduced (groupPadX, groupPadY);
    const auto afterKnobs = knobGap + 8 + 1 + 8 + knobGap;
    const auto columnW = juce::jmin ((float) kit::TickKnob::columnW,
                                     (float) (groupInner.getWidth() - rightW - afterKnobs - (numKnobs - 1) * knobGap) / (float) numKnobs);
    const auto knobsRight = (float) groupInner.getX() + columnW * (float) numKnobs + (float) ((numKnobs - 1) * knobGap);
    dividerKnobs = juce::Rectangle<int> (juce::roundToInt (knobsRight) + knobGap + 8, groupInner.getY(), 1, groupInner.getHeight());
    const auto rightX = dividerKnobs.getRight() + 8 + knobGap;

    for (int i = 0; i < numKnobs; ++i)
    {
        const auto centre = (float) groupInner.getX() + columnW * 0.5f + (columnW + (float) knobGap) * (float) i;
        knobs[(size_t) i].setBounds (juce::roundToInt (centre - kit::TickKnob::columnW * 0.5f), groupInner.getY() - kit::TickKnob::knobTop,
                                     kit::TickKnob::columnW, kit::TickKnob::height);
    }

    auto y = groupInner.getY() + 4;
    detectorLabel = { rightX, y, rightW, 14 };
    y += 14 + rightColGap;
    detector.setBounds (rightX, y, segmentWidth (detector), rowH);
    y += rowH + rightColGap;
    stereoLabel = { rightX, y, rightW, 14 };
    y += 14 + rightColGap;
    stereo.setBounds (rightX, y, segmentWidth (stereo), rowH);
    y += rowH + rightColGap;
    helpBox = { rightX, y, helpMaxW, helpH };
}

void StudioGateStage::paint (juce::Graphics& g)
{
    using theme::paint::text;

    if (look == Look::rack)
        return;   // the Rack paints itself

    // The mode row's lines and the Key label.
    g.setColour (juce::Colour (divider));
    g.fillRect (dividerRow1);
    g.fillRect (dividerRow2);
    text (g, "Key", keyLabel.toFloat(), labelStyle, labelInk);

    // The knob group.
    const auto r = group.toFloat();
    g.setColour (juce::Colour (groupFill));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (juce::Colours::white.withAlpha (0.03f));
    g.fillRect (r.reduced (7.0f, 0.0f).withHeight (1.0f).translated (0.0f, 1.0f));
    g.setColour (juce::Colour (groupBorder));
    g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.0f);

    g.setColour (juce::Colour (divider));
    g.fillRect (dividerKnobs);
    text (g, "Detector", detectorLabel.toFloat(), labelStyle, labelInk);
    text (g, "Stereo", stereoLabel.toFloat(), labelStyle, labelInk);

    if (helpShown && helpText.isNotEmpty())
    {
        juce::AttributedString help;
        help.append (helpText, theme::font (helpStyle), juce::Colour (helpInk));
        help.setLineSpacing (helpLine - theme::font (helpStyle).getHeight());
        juce::TextLayout layout;
        layout.createLayout (help, (float) helpMaxW);
        layout.draw (g, helpBox.toFloat());
    }
}

} // namespace encore
