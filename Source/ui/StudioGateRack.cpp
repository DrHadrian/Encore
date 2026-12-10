// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/StudioGateRack.h"

#include "ui/PedalGateStage.h"
#include "ui/kit/FxArt.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Paint.h"

namespace encore
{

namespace x4 = theme::fx::x4;
namespace gate = theme::fx::gate;
using theme::type::Style;
using theme::type::Weight;

namespace
{
    // Board X4Rack, in face px (864 x 477).
    constexpr float faceW = x4::faceW, faceH = x4::faceH;
    constexpr int padTop = 8, padX = 10, padBottom = 10;          // the stage round the rack
    constexpr int keyGap = 4, groupGap = 10, spacer = 14, stripSpacer = 10;
    constexpr int topKeyH = 20, onKeyH = 24, stripKeyH = 24, onKeyMinW = 52;
    constexpr float topRowMid = 31.0f, stripMid = 74.0f;
    constexpr float cellW = 776.0f / 7.0f, cellStripY = 222.0f, cellStripH = 44.0f;

    constexpr Style printStyle   { 8.5f, Weight::bold, 0.16f, true };        // MODE, KEY, GR
    constexpr Style modelStyle   { 11.0f, Weight::extraBold, 0.2f, true };   // X4
    constexpr Style cellName     { 8.5f, Weight::bold, 0.14f, true };
    constexpr Style cellValue    { 12.0f, Weight::semibold, 0.0f, false, true };
    constexpr Style readoutStyle { 10.0f, Weight::regular, 0.0f, false, true };
    constexpr Style keyReadoutStyle { 10.5f, Weight::regular, 0.0f, false, true };
    constexpr Style softStyle    { 10.0f, Weight::semibold };
    constexpr Style softLabel    { 9.5f, Weight::regular };

    constexpr juce::uint32 cellLine = 0xff1F2024, thresholdCellLine = 0xff3A3B40, valueInk = 0xffF2F2F4, greyedInk = 0xff6E6E75;
    constexpr juce::uint32 tick = 0x99E8EEF6, insetFill = 0xe608090A, softBoxFill = 0xeb08090A, softOff = 0xff8C8C93;

    const char* const mainIds[] = { "range", "ratio", "attack", "hold", "release", "hysteresis" };
    const char* const keyIds[] = { "keyHp", "keyLp", "detectorTime", "lookaheadTime", "detector", "stereoLink" };
    const char* const mainNames[] = { "RANGE", "RATIO", "ATTACK", "HOLD", "RELEASE", "HYST" };
    const char* const keyNames[] = { "KEY HP", "KEY LP", "DET TIME", "LOOK-AHEAD", "DETECTOR", "STEREO" };

    /** A child that paints with a function (the screen's panels over the display). */
    struct Painted final : public juce::Component
    {
        std::function<void (juce::Graphics&, juce::Rectangle<float>)> painter;
        Painted() { setInterceptsMouseClicks (false, true); }
        void paint (juce::Graphics& g) override { if (painter != nullptr) painter (g, getLocalBounds().toFloat()); }
    };

    juce::Point<float> encoderCentre (int i) { return { x4::screenX + cellW * ((float) i + 0.5f), x4::encoderY }; }

    /** A readout window (the look-ahead's, the key's): #0B0C0E, radius 3, inset 0 1 3 black 90 %, a 1 px light under it. */
    void paintReadout (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.0f), 3.0f);
        theme::paint::inset (g, r, x4::colour::readoutFill, x4::colour::readoutFill, 3.0f, 0xe6000000);
    }
}

//==============================================================================
/** The face: the art, the print, the readouts, the cells' frame, the ticks and the GR ladder; the
    keys, encoders and screen on it. Drawn at 864 x 477 and scaled by its transform. */
class StudioGateStage::Rack::Face final : public juce::Component
{
public:
    explicit Face (Rack& r) : rack (r)
    {
        setSize ((int) faceW, (int) faceH);
        setTitle ("Studio Gate, rack look");
        setInterceptsMouseClicks (false, true);
    }

    void paint (juce::Graphics& g) override
    {
        using theme::paint::text;
        auto& st = rack.stage;

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (kit::fxArt::get ("x4/x4_face.png"), getLocalBounds().toFloat());

        // The top row's print: the wordmark, X4, MODE.
        theme::drawLogo (g, { 44.0f, 23.0f, 93.0f, 16.0f }, juce::Colour (0xffE6E7EA), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid);
        text (g, "X4", { 147.0f, topRowMid - 7.0f, 40.0f, 14.0f }, modelStyle, x4::colour::printModel);
        const auto modeW = theme::textWidth (theme::font (printStyle), "MODE");
        text (g, "MODE", { (float) rack.modeKeys[0]->getX() - (float) groupGap - modeW - 1.0f, topRowMid - 5.0f, modeW + 2.0f, 10.0f }, printStyle,
              x4::colour::printLabel);

        // The look-ahead readout: its time, or OFF; amber over this computer's limit.
        const auto laOn = st.parameterValue ("lookahead") >= 0.5f && ! st.isFollowing();
        paintReadout (g, laReadout);
        text (g, laOn ? st.lookAheadTime.getText() : juce::String ("OFF"), laReadout.reduced (7.0f, 0.0f), readoutStyle,
              laOn ? (st.lookAheadOverLimit ? 0xffFFB340u : 0xffE6E7EAu) : 0xff8C8C93u, juce::Justification::centredRight);

        // The key strip: KEY and the key's readout (blue; amber when the input isn't here).
        text (g, "KEY", { 52.0f, stripMid - 5.0f, 30.0f, 10.0f }, printStyle, x4::colour::printLabel);
        {
            juce::Graphics::ScopedSaveState save (g);

            if (st.whyNot ("key").isNotEmpty())
                g.beginTransparencyLayer (0.45f);

            paintReadout (g, keyReadout);
            const auto missing = st.block.getKeyState() == GateBlock::KeyState::inputNotHere;
            g.setFont (theme::font (keyReadoutStyle));
            g.setColour (juce::Colour (missing ? 0xffFFD27Au : x4::colour::keyReadout));
            g.drawText (st.keyButton.getButtonText(), keyReadout.reduced (8.0f, 0.0f), juce::Justification::centredLeft, true);

            if (st.whyNot ("key").isNotEmpty())
                g.endTransparencyLayer();
        }

        // The screen's well (its content is the Screen, faded while off).
        const auto screen = juce::Rectangle<float> (x4::screenX, x4::screenY, x4::screenW, x4::screenH);
        g.setColour (juce::Colour (x4::colour::screen));
        g.fillRoundedRectangle (screen, 5.0f);
        {
            juce::Graphics::ScopedSaveState save (g);
            juce::Path inside, outside;
            inside.addRoundedRectangle (screen, 5.0f);
            g.reduceClipRegion (inside);
            outside.addRectangle (screen.expanded (16.0f));
            outside.addRoundedRectangle (screen, 5.0f);
            outside.setUsingNonZeroWinding (false);
            juce::DropShadow (juce::Colours::black.withAlpha (0.95f), 8, { 0, 3 }).drawForPath (g, outside);
        }

        // The ticks from the cells down to the encoders (faded with a greyed encoder), THRESHOLD's shorter.
        for (int i = 0; i < 6; ++i)
        {
            const auto c = encoderCentre (i);
            g.setColour (juce::Colour (tick).withMultipliedAlpha (rack.encoders[(size_t) i]->isGreyed() ? 0.55f : 1.0f));
            g.fillRect (juce::Rectangle<float> (c.x - 0.5f, 370.0f, 1.0f, 10.0f));
        }

        g.setColour (juce::Colour (tick));
        g.fillRect (juce::Rectangle<float> (x4::thresholdX - 0.5f, 370.0f, 1.0f, 6.0f));

        // The GR ladder under THRESHOLD: 8 LEDs, lit at 3, 6, 10, 15, 20, 30, 45 and 60 dB.
        const auto grW = theme::textWidth (theme::font ({ 8.5f, Weight::bold, 0.1f, true }), "GR");
        const auto ladderW = grW + 4.0f + 8.0f * x4::keyLed + 7.0f * 4.0f;
        auto x = x4::thresholdX - ladderW * 0.5f;
        text (g, "GR", { x, 444.0f, grW + 2.0f, 10.0f }, { 8.5f, Weight::bold, 0.1f, true }, x4::colour::printLabel);
        x += grW + 4.0f;

        for (int i = 0; i < 8; ++i)
        {
            const auto led = juce::Rectangle<float> (x + (x4::keyLed + 4.0f) * (float) i, 449.0f - x4::keyLed * 0.5f, x4::keyLed, x4::keyLed);
            const auto lit = rack.grDb >= x4::grSteps[i] - 0.01f;

            if (lit)
            {
                juce::Path p;
                p.addRoundedRectangle (led, 1.0f);
                juce::DropShadow (juce::Colour (0x99D9685E), 4, {}).drawForPath (g, p);
            }

            g.setColour (juce::Colour (lit ? (i < 5 ? x4::colour::grLadderLow : x4::colour::grLadderHigh) : x4::colour::ringUnlit));
            g.fillRoundedRectangle (led, 1.0f);
        }
    }

    juce::Rectangle<float> laReadout, keyReadout;

private:
    Rack& rack;
};

//==============================================================================
/** The screen's content (faded to 45 % while the block is off, as the board's): the display, the
    soft keys' box, the transfer inset and the cells naming each encoder's function. */
class StudioGateStage::Rack::Screen final : public juce::Component
{
public:
    explicit Screen (Rack& r) : rack (r) { setInterceptsMouseClicks (false, true); }

    void paint (juce::Graphics& g) override
    {
        using theme::paint::text;

        // The cells: what each encoder below does now, THRESHOLD last.
        g.setColour (juce::Colour (cellLine));
        g.fillRect (juce::Rectangle<float> (0.0f, cellStripY, x4::screenW, 1.0f));

        for (int i = 0; i < 7; ++i)
        {
            const auto cell = juce::Rectangle<float> (cellW * (float) i, cellStripY + 1.0f, cellW, cellStripH - 1.0f);
            const auto isThreshold = i == 6;
            const auto greyed = isThreshold ? rack.threshold.isGreyed() : rack.encoders[(size_t) i]->isGreyed();

            if (isThreshold)
            {
                g.setColour (juce::Colours::white.withAlpha (rack.turning == 6 ? 0.08f : 0.03f));
                g.fillRect (cell);
            }
            else if (rack.turning == i)
            {
                g.setColour (juce::Colour (x4::colour::cellTurning));
                g.fillRect (cell);
            }

            if (i > 0)
            {
                g.setColour (juce::Colour (isThreshold ? thresholdCellLine : cellLine));
                g.fillRect (cell.withWidth (1.0f));
            }

            const auto [name, value] = rack.cellText (i);
            juce::Graphics::ScopedSaveState save (g);

            if (greyed && ! isThreshold)
                g.beginTransparencyLayer (0.55f);

            text (g, name, { cell.getX(), cell.getY() + 8.0f, cell.getWidth(), 10.0f }, cellName, 0xff8C8C93, juce::Justification::centred);
            const auto ink = isThreshold ? (greyed ? 0xff8C8C93u : gate::colour::threshold) : (greyed ? greyedInk : valueInk);
            text (g, value, { cell.getX() - 4.0f, cell.getY() + 20.0f, cell.getWidth() + 8.0f, 15.0f }, cellValue, ink, juce::Justification::centred);

            if (greyed && ! isThreshold)
                g.endTransparencyLayer();
        }
    }

    juce::Rectangle<float> softDivider, smartLabel;   // in the soft keys' box

private:
    Rack& rack;
};

//==============================================================================
/** A screen soft key (Transfer, the Smart curve's Gate | Expander): 18 px, radius 3, 10 px
    semibold; on: #2A2B30 and white, off: no fill and grey. Mouse only. */
class StudioGateStage::Rack::SoftKey final : public juce::Button
{
public:
    explicit SoftKey (const juce::String& text) : juce::Button (text)
    {
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        setTitle (text);
    }

    int idealWidth() const { return juce::roundToInt (theme::textWidth (theme::font (softStyle), getButtonText()) + 14.0f); }

    void paintButton (juce::Graphics& g, bool, bool) override
    {
        const auto r = getLocalBounds().toFloat();

        if (getToggleState())
        {
            g.setColour (juce::Colour (x4::colour::softKeyOn));
            g.fillRoundedRectangle (r, 3.0f);
        }

        theme::paint::text (g, getButtonText(), r, softStyle, getToggleState() ? valueInk : softOff, juce::Justification::centred);
    }
};

//==============================================================================
StudioGateStage::Rack::Rack (StudioGateStage& s) : stage (s)
{
    setInterceptsMouseClicks (false, true);
    face = std::make_unique<Face> (*this);
    addAndMakeVisible (*face);

    // The mode keys (red LEDs), LOOK-AHEAD (amber), ON (red).
    const juce::StringArray modes { "GATE", "EXPANDER", "DUCKER", "SMART" };
    const juce::StringArray tips { "Below the threshold it turns down by Range", "Quiet parts get quieter by the Ratio, down to Range",
                                   "Turns down while the key is loud",
                                   "Adapts by itself, like the Pedal Gate: the threshold follows the noise floor, the release follows the note" };

    for (int i = 0; i < 4; ++i)
    {
        auto& k = modeKeys[(size_t) i];
        k = std::make_unique<kit::RackKey> (modes[i]);
        k->setTitle ("Mode " + modes[i].substring (0, 1) + modes[i].substring (1).toLowerCase());
        k->setLiveTooltip (tips[i]);
        k->onClick = [this, i] { stage.setParameter ("mode", (float) i); };
        face->addAndMakeVisible (*k);
    }

    lookAheadKey.setLedColour (x4::colour::keyLedAmber);
    lookAheadKey.onClick = [this]
    {
        if (! lookAheadKey.isGreyed())
            stage.setParameter ("lookahead", stage.parameterValue ("lookahead") >= 0.5f ? 0.0f : 1.0f);
    };
    onKey.setTitle ("Studio Gate on");
    onKey.setLiveTooltip ("On: the gate is processing. Off: bypassed (asleep)");
    onKey.onClick = [this]
    {
        stage.block.setEnabled (! stage.block.isEnabled());
        stage.refresh();

        if (stage.onPowerToggled != nullptr)
            stage.onPowerToggled();

        if (stage.onEdited != nullptr)
            stage.onEdited();
    };

    sourceKey.onClick = [this]
    {
        if (! sourceKey.isGreyed() && stage.onKeyMenu != nullptr)
            stage.onKeyMenu (sourceKey);
    };
    sourceKey.setTriggeredOnMouseDown (true);

    // LISTEN (blue): held, pointer down to up; Edit only, not saved.
    listenKey.setLedColour (x4::colour::keyLedBlue);
    listenKey.setTitle ("Listen to the key");
    listenKey.onStateChange = [this]
    {
        const auto down = listenKey.isDown() && ! listenKey.isGreyed();

        if (down != listening)
        {
            listening = down;
            stage.setListening (down);
            listenKey.setLit (down);
        }
    };

    mainKey.setLiveTooltip ("The encoders set Range, Ratio, Attack, Hold, Release, Hysteresis");
    keyPageKey.setLiveTooltip ("The encoders set the key high-pass and low-pass, detector time, look-ahead time, detector and stereo");
    mainKey.onClick = [this] { setPage (Page::main); };
    keyPageKey.onClick = [this] { setPage (Page::key); };
    peakKey.onClick = [this] { if (! peakKey.isGreyed()) stage.setParameter ("detector", 0.0f); };
    rmsKey.onClick = [this] { if (! rmsKey.isGreyed()) stage.setParameter ("detector", 1.0f); };
    linkKey.setLiveTooltip ("Stereo: both sides open together (lit) or each side on its own");
    linkKey.onClick = [this] { stage.setParameter ("stereoLink", stage.parameterValue ("stereoLink") >= 0.5f ? 0.0f : 1.0f); };

    for (auto* k : { &lookAheadKey, &onKey, &sourceKey, &listenKey, &mainKey, &keyPageKey, &peakKey, &rmsKey, &linkKey })
        face->addAndMakeVisible (*k);

    // The encoders: their page's functions; THRESHOLD (amber).
    for (int i = 0; i < 6; ++i)
    {
        auto& e = encoders[(size_t) i];
        e = std::make_unique<kit::RackEncoder>();
        e->onChange = [this, i] (float p) { setEncoderProportion (i, p); };
        e->onDragging = [this, i] (bool d)
        {
            turning = d ? i : -1;
            screen->repaint();
        };
        e->onReset = [this, i]
        {
            if (auto* p = stage.block.findParameter (encoderParameter (i)))
                stage.setParameter (p->getSpec().id, p->getSpec().defaultValue);
        };
        e->onMenu = [this, i] (juce::Component& target)
        {
            if (stage.onExpressionMenu != nullptr)
                stage.onExpressionMenu (encoderParameter (i), target);
        };
        face->addAndMakeVisible (*e);
    }

    threshold.onChange = [this] (float p) { setEncoderProportion (6, p); };
    threshold.onDragging = [this] (bool d)
    {
        turning = d ? 6 : -1;
        screen->repaint();
    };
    threshold.onReset = [this]
    {
        if (auto* p = stage.block.findParameter (stage.knobParameter (0)))
            stage.setParameter (p->getSpec().id, p->getSpec().defaultValue);
    };
    threshold.onMenu = [this] (juce::Component& target)
    {
        if (stage.onExpressionMenu != nullptr)
            stage.onExpressionMenu (stage.knobParameter (0), target);
    };
    face->addAndMakeVisible (threshold);

    // The screen: the display, the soft keys, the transfer inset.
    screen = std::make_unique<Screen> (*this);
    face->addAndMakeVisible (*screen);
    screen->addAndMakeVisible (display);
    display.onThresholdChanged = stage.display.onThresholdChanged;
    display.onThresholdDragging = [this] (bool active)
    {
        turning = active ? 6 : -1;
        stage.draggingLine = active;
        stage.updateDisplay();
        screen->repaint();
    };
    transfer.setRackInset (true);

    // Over the display: the transfer inset (its box, TRANSFER under the curve) ...
    auto inset = std::make_unique<Painted>();
    inset->painter = [] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (insetFill));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colour (cellLine));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        theme::paint::text (g, "TRANSFER", { 0.0f, 117.0f, r.getWidth(), 10.0f }, cellName, 0xff8C8C93, juce::Justification::centred);
    };
    inset->addAndMakeVisible (transfer);
    insetPanel = std::move (inset);
    screen->addAndMakeVisible (*insetPanel);

    // ... and the soft keys' box (in Smart: a line, "Smart curve" and the pair).
    auto box = std::make_unique<Painted>();
    box->painter = [this] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (softBoxFill));
        g.fillRoundedRectangle (r, 4.0f);

        if (stage.modeIndex() == (int) StudioGateBlock::Mode::smart)
        {
            g.setColour (juce::Colour (0xff2A2B30));
            g.fillRect (screen->softDivider);
            theme::paint::text (g, "Smart curve", screen->smartLabel, softLabel, softOff);
        }
    };
    softPanel = std::move (box);
    screen->addAndMakeVisible (*softPanel);

    softKeys[0] = std::make_unique<SoftKey> ("Transfer");
    softKeys[1] = std::make_unique<SoftKey> ("Gate");
    softKeys[2] = std::make_unique<SoftKey> ("Expander");
    softKeys[0]->onClick = [this] { setTransferShown (! transferShown); };
    softKeys[1]->onClick = [this] { stage.setParameter ("smartCurve", 0.0f); };
    softKeys[2]->onClick = [this] { stage.setParameter ("smartCurve", 1.0f); };
    softKeys[1]->setTooltip ("How Smart turns the noise down: Gate mutes by Range, Expander turns it down by the Ratio");
    softKeys[2]->setTooltip (softKeys[1]->getTooltip());

    for (auto& k : softKeys)
        softPanel->addAndMakeVisible (*k);

    layoutFace();
}

StudioGateStage::Rack::~Rack()
{
    if (listening)
        stage.setListening (false);
}

void StudioGateStage::Rack::setDisplayActive (bool active)
{
    display.setGate (active ? &stage.block : nullptr);   // hidden: no feed for it
}

void StudioGateStage::Rack::setPage (Page p)
{
    if (p != page)
    {
        page = p;
        update();
    }
}

void StudioGateStage::Rack::setTransferShown (bool shown)
{
    if (shown != transferShown)
    {
        transferShown = shown;
        update();
    }
}

juce::String StudioGateStage::Rack::encoderParameter (int index) const
{
    if (index == 6)
        return stage.knobParameter (0);

    return (page == Page::main ? mainIds : keyIds)[juce::jlimit (0, 5, index)];
}

std::pair<juce::String, juce::String> StudioGateStage::Rack::cellText (int index) const
{
    if (index == 6)
        return { "THRESHOLD", stage.knobs[0].getValueText() };

    const auto id = encoderParameter (index);
    const auto name = juce::String ((page == Page::main ? mainNames : keyNames)[juce::jlimit (0, 5, index)]);
    auto* p = stage.block.findParameter (id);

    if (p == nullptr)
        return { name, {} };

    if (id == "lookaheadTime" && (stage.parameterValue ("lookahead") < 0.5f || stage.isFollowing()))
        return { name, "OFF" };

    return { name, StudioGateStage::valueText (*p, p->getValue()) };
}

int StudioGateStage::Rack::numGrLedsLit() const noexcept
{
    int n = 0;

    for (const auto step : x4::grSteps)
        n += grDb >= step - 0.01f ? 1 : 0;

    return n;
}

void StudioGateStage::Rack::setEncoderProportion (int index, float proportion)
{
    const auto id = encoderParameter (index);

    // The detector and stereo encoders pick their choice (the ring's half way).
    if (id == "detector" || id == "stereoLink")
        stage.setParameter (id, proportion >= 0.5f ? 1.0f : 0.0f);
    else if (index == 6 && stage.isFollowing())
        return;
    else
        stage.setProportion (id, proportion);
}

void StudioGateStage::Rack::update()
{
    auto& st = stage;

    // The GR ladder is live; the rest repaints only when something it shows changed.
    const auto gr = st.block.isEnabled() ? juce::jlimit (0.0f, 90.0f, st.block.getGainReductionDb()) : 0.0f;

    if (std::abs (gr - grDb) > 0.25f)
    {
        grDb = gr;
        face->repaint (juce::Rectangle<int> (700, 436, 130, 26));
    }

    juce::String state;
    state << (int) page << (int) transferShown << (int) st.block.isEnabled() << (int) st.block.getLinkState() << (int) st.block.getKeyState()
          << (int) st.lookAheadOverLimit << st.keyButton.getButtonText() << (st.getLeaderName != nullptr ? st.getLeaderName() : juce::String());

    for (auto& p : st.block.getParameters())
        state << ' ' << p->getValue();

    if (state == st.rackState)
        return;

    st.rackState = state;
    const auto mode = st.modeIndex();
    const auto smart = mode == (int) StudioGateBlock::Mode::smart;

    for (int i = 0; i < 4; ++i)
        modeKeys[(size_t) i]->setLit (i == mode);

    const auto laWhy = st.whyNot ("la");
    lookAheadKey.setLit (st.parameterValue ("lookahead") >= 0.5f && ! st.isFollowing());
    lookAheadKey.setGreyed (laWhy.isNotEmpty(), laWhy);
    lookAheadKey.setLiveTooltip ("Opens just before the attack; adds latency. The time is on the KEY page");
    onKey.setLit (st.block.isEnabled());

    const auto keyWhy = st.whyNot ("key");
    sourceKey.setGreyed (keyWhy.isNotEmpty(), keyWhy);
    sourceKey.setLiveTooltip ("Pick what the gate listens to: its own input, the clean guitar, another input, a block earlier in the chain");
    const auto listenWhy = st.whyNot ("listen");
    listenKey.setGreyed (listenWhy.isNotEmpty(), listenWhy);
    listenKey.setLiveTooltip ("Hold to hear what the detector hears (Edit only, not saved)");

    mainKey.setLit (page == Page::main);
    keyPageKey.setLit (page == Page::key);

    const auto detWhy = st.whyNot ("detector");
    const auto rms = st.parameterValue ("detector") >= 0.5f;
    peakKey.setLit (! rms);
    rmsKey.setLit (rms);
    peakKey.setGreyed (detWhy.isNotEmpty(), detWhy);
    rmsKey.setGreyed (detWhy.isNotEmpty(), detWhy);
    peakKey.setLiveTooltip ("Detector: fast, follows every peak");
    rmsKey.setLiveTooltip ("Detector: smoother, follows loudness");
    linkKey.setLit (st.parameterValue ("stereoLink") < 0.5f);

    // The six encoders: the page's functions, greyed with the stage's reasons.
    for (int i = 0; i < 6; ++i)
    {
        auto& e = *encoders[(size_t) i];
        const auto id = encoderParameter (i);
        auto* p = st.block.findParameter (id);

        if (p == nullptr)
            continue;

        const auto control = id == "ratio" ? "ratio" : id == "hysteresis" ? "hyst" : id == "detectorTime" ? "dt" : id == "lookaheadTime" ? "laTime"
                           : id == "keyHp" || id == "keyLp" ? "filter" : id == "detector" ? "detector" : "";
        const auto why = juce::String (control).isNotEmpty() ? st.whyNot (control) : juce::String();
        const auto& range = p->getSpec().range;
        const auto choice = id == "detector" || id == "stereoLink";
        e.setValue (choice ? (p->getValue() >= 0.5f ? 1.0f : 0.0f) : range.convertTo0to1 (p->getValue()),
                    p->getSpec().name + " " + cellText (i).second);
        const auto linearDb = p->getSpec().unit == "dB" && juce::approximatelyEqual (range.skew, 1.0f);
        e.setKeySteps (choice ? 1.0f : linearDb ? 0.5f / (range.end - range.start) : 0.01f, choice ? 1.0f : linearDb ? 0.1f / (range.end - range.start) : 0.002f);
        e.setGreyed (why.isNotEmpty(), why);
        e.setLiveTooltip ((id == "hysteresis" ? juce::String ("Hysteresis: how far below the threshold the level must fall before the gate closes (or a ducker lets go)")
                                              : p->getSpec().name)
                          + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 turn to change \xc2\xb7 push to reset")));
    }

    // THRESHOLD (Threshold (Smart) in Smart; a follower's shows the leader's).
    {
        auto* thr = st.block.findParameter ("threshold");
        const auto why = st.whyNot ("thr");
        const auto id = st.knobParameter (0);
        auto* p = st.block.findParameter (id);
        const auto proportion = st.isFollowing() ? thr->getSpec().range.convertTo0to1 (juce::jlimit (-90.0f, 0.0f, st.thresholdDb()))
                                                 : p->getSpec().range.convertTo0to1 (p->getValue());
        threshold.setValue (proportion, (smart ? "Threshold (Smart) " : "Threshold ") + st.knobs[0].getValueText());
        threshold.setKeySteps (0.5f / (p->getSpec().range.end - p->getSpec().range.start), 0.1f / (p->getSpec().range.end - p->getSpec().range.start));
        threshold.setGreyed (why.isNotEmpty(), why);
        threshold.setLiveTooltip ((smart ? juce::String ("Threshold (Smart): above the learned noise floor") : juce::String ("Threshold"))
                                  + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 turn to change \xc2\xb7 push to reset")));
    }

    // The soft keys: Transfer, and in Smart the curve pair.
    softKeys[0]->setToggleState (transferShown, juce::dontSendNotification);
    softKeys[1]->setVisible (smart);
    softKeys[2]->setVisible (smart);
    softKeys[1]->setToggleState (st.parameterValue ("smartCurve") < 0.5f, juce::dontSendNotification);
    softKeys[2]->setToggleState (st.parameterValue ("smartCurve") >= 0.5f, juce::dontSendNotification);
    insetPanel->setVisible (transferShown);
    transfer.setCurve (st.transfer.getCurve());
    display.setChipLeft (transferShown ? 140.0f : 8.0f);
    screen->setAlpha (st.block.isEnabled() ? 1.0f : 0.45f);

    layoutFace();
    face->repaint();
    screen->repaint();
}

juce::Rectangle<float> StudioGateStage::Rack::getFaceBounds() const noexcept
{
    return face->getBounds().toFloat().transformedBy (face->getTransform());
}

void StudioGateStage::Rack::layoutFace()
{
    // The top row, from the right: ON, the look-ahead readout, LOOK-AHEAD, the mode keys, MODE.
    auto right = 820;
    const auto onW = juce::jmax (onKeyMinW, onKey.idealWidth());
    onKey.setBounds (right - onW, juce::roundToInt (topRowMid) - onKeyH / 2, onW, onKeyH);
    right = onKey.getX() - groupGap - spacer - groupGap;
    face->laReadout = juce::Rectangle<float> ((float) right - 56.0f, topRowMid - 10.0f, 56.0f, 20.0f);
    right -= 56 + groupGap;
    const auto laW = lookAheadKey.idealWidth();
    lookAheadKey.setBounds (right - laW, juce::roundToInt (topRowMid) - topKeyH / 2, laW, topKeyH);
    right = lookAheadKey.getX() - groupGap - spacer - groupGap;

    for (int i = 3; i >= 0; --i)
    {
        auto& k = *modeKeys[(size_t) i];
        const auto w = k.idealWidth();
        k.setBounds (right - w, juce::roundToInt (topRowMid) - topKeyH / 2, w, topKeyH);
        right = k.getX() - keyGap;
    }

    // The key strip: KEY, the readout, SOURCE ▸, LISTEN; from the right LINK L/R, PEAK RMS, MAIN KEY.
    const auto stripY = juce::roundToInt (stripMid) - stripKeyH / 2;
    const auto keyLabelW = theme::textWidth (theme::font (printStyle), "KEY");
    const auto readoutW = juce::jlimit (150.0f, 170.0f, theme::textWidth (theme::font (keyReadoutStyle), stage.keyButton.getButtonText()) + 16.0f);
    face->keyReadout = juce::Rectangle<float> (52.0f + keyLabelW + 4.0f + (float) keyGap, stripMid - 11.0f, readoutW, 22.0f);
    auto x = juce::roundToInt (face->keyReadout.getRight()) + keyGap;

    for (auto* k : { &sourceKey, &listenKey })
    {
        const auto w = k->idealWidth();
        k->setBounds (x, stripY, w, stripKeyH);
        x += w + keyGap;
    }

    right = 812;

    for (auto* k : std::initializer_list<kit::RackKey*> { &linkKey, nullptr, &rmsKey, &peakKey, nullptr, &keyPageKey, &mainKey })
    {
        if (k == nullptr)
        {
            right -= stripSpacer + keyGap;
            continue;
        }

        const auto w = k->idealWidth();
        k->setBounds (right - w, stripY, w, stripKeyH);
        right = k->getX() - keyGap;
    }

    // The encoders and THRESHOLD.
    for (int i = 0; i < 6; ++i)
    {
        const auto side = kit::RackEncoder::sideFor (false);
        encoders[(size_t) i]->setBounds (juce::Rectangle<int> (side, side).withCentre (encoderCentre (i).roundToInt()));
    }

    threshold.setBounds (juce::Rectangle<int> (kit::RackEncoder::sideFor (true), kit::RackEncoder::sideFor (true))
                             .withCentre (juce::Point<float> (x4::thresholdX, x4::thresholdY).roundToInt()));

    // The screen.
    screen->setBounds ((int) x4::screenX, (int) x4::screenY, (int) x4::screenW, (int) x4::screenH);
    display.setBounds (0, 0, (int) x4::screenW, (int) cellStripY);
    insetPanel->setBounds (8, 30, 120, 132);
    transfer.setBounds (5, 5, 110, 110);

    // The soft keys in their box (2 px in, 3 apart), the box at (6, 5) on the screen.
    auto sx = 2.0f;
    const auto softY = 2.0f;
    auto* transferKey = static_cast<SoftKey*> (softKeys[0].get());
    transferKey->setBounds (juce::roundToInt (sx), juce::roundToInt (softY), transferKey->idealWidth(), 18);
    sx += (float) transferKey->idealWidth();

    if (softKeys[1]->isVisible())
    {
        screen->softDivider = { sx + 6.0f, softY + 3.0f, 1.0f, 12.0f };
        sx += 6.0f + 1.0f + 4.0f;
        const auto labelW = theme::textWidth (theme::font (softLabel), "Smart curve");
        screen->smartLabel = { sx, softY, labelW + 1.0f, 18.0f };
        sx += labelW + 2.0f + 3.0f;

        for (int i = 1; i <= 2; ++i)
        {
            auto* k = static_cast<SoftKey*> (softKeys[(size_t) i].get());
            k->setBounds (juce::roundToInt (sx), juce::roundToInt (softY), k->idealWidth(), 18);
            sx += (float) k->idealWidth() + 3.0f;
        }

        sx -= 3.0f;
    }

    softPanel->setBounds (6, 5, juce::roundToInt (sx + 2.0f), 22);
}

void StudioGateStage::Rack::resized()
{
    // 864 x 477 at 1.0, centred, or scaled to fit (padding 8 10 10).
    const auto area = getLocalBounds().withTrimmedTop (padTop).withTrimmedBottom (padBottom).reduced (padX, 0).toFloat();
    scale = juce::jmin (1.0f, area.getWidth() / faceW, area.getHeight() / faceH);
    const auto w = faceW * scale, h = faceH * scale;
    const auto x = area.getX() + (area.getWidth() - w) * 0.5f, y = area.getY() + (area.getHeight() - h) * 0.5f;
    face->setTransform (juce::AffineTransform::scale (scale).translated (std::round (x), std::round (y)));
}

void StudioGateStage::Rack::paint (juce::Graphics& g)
{
    // The rack's drop shadow (0 18 px, blur 16, black 50 %).
    const auto r = getFaceBounds();
    juce::Path p;
    p.addRectangle (r);
    juce::DropShadow (juce::Colours::black.withAlpha (0.5f), juce::roundToInt (16.0f * scale), { 0, juce::roundToInt (18.0f * scale) }).drawForPath (g, p);
}

} // namespace encore
