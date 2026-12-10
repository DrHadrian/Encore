// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "ui/StudioGateStage.h"
#include "ui/kit/RackEncoder.h"
#include "ui/kit/RackKey.h"

namespace encore
{

/** The X4, look Rack (fx-gates-README §4, board X4Rack; design/RACK-GUIDELINE.md): the
    6U face (x4_face.png at 2x, 864 x 477), drawn at 1.0 centred in the block stage, or
    scaled to fit (0.62 at 1180 x 720), with its drop shadow. On it, live:
    - the top row: the wordmark, X4, MODE and the mode keys, LOOK-AHEAD with its
      readout (OFF when off), ON;
    - the key strip: KEY, the key's readout, SOURCE ▸ (the key menu), LISTEN (held),
      the pages MAIN | KEY, PEAK | RMS, LINK L/R;
    - the screen: the gate display (rack style), the soft keys (Transfer; in Smart
      the Smart curve pair), the transfer inset, and the cells naming what each
      encoder below does now, THRESHOLD last;
    - six encoders (the page's functions) and THRESHOLD with its amber ring and the
      GR ladder.
    The page and Transfer are this panel's (not saved, not undo steps). Everything it
    edits goes through its stage (the same parameters, reasons and words as the
    Display look). Message thread. */
class StudioGateStage::Rack final : public juce::Component
{
public:
    explicit Rack (StudioGateStage&);
    ~Rack() override;

    enum class Page { main, key };

    void setPage (Page);
    Page getPage() const noexcept { return page; }
    void setTransferShown (bool);
    bool isTransferShown() const noexcept { return transferShown; }

    /** The face's scale in the stage (1.0, or smaller to fit). */
    float getScale() const noexcept { return scale; }
    juce::Rectangle<float> getFaceBounds() const noexcept;   // in this component

    /** From the stage: the block's state, the GR ladder, the display's feed. */
    void update();
    void setDisplayActive (bool);

    kit::RackKey& getModeKey (int mode) noexcept       { return *modeKeys[(size_t) mode]; }
    kit::RackKey& getLookAheadKey() noexcept          { return lookAheadKey; }
    kit::RackKey& getOnKey() noexcept                 { return onKey; }
    kit::RackKey& getSourceKey() noexcept             { return sourceKey; }
    kit::RackKey& getListenKey() noexcept             { return listenKey; }
    kit::RackKey& getPageKey (Page p) noexcept        { return p == Page::main ? mainKey : keyPageKey; }
    kit::RackKey& getDetectorKey (int i) noexcept     { return i == 0 ? peakKey : rmsKey; }
    kit::RackKey& getLinkKey() noexcept               { return linkKey; }
    kit::RackEncoder& getEncoder (int i) noexcept     { return *encoders[(size_t) i]; }
    kit::RackEncoder& getThreshold() noexcept         { return threshold; }
    GateDisplay& getDisplay() noexcept                { return display; }
    GateTransfer& getTransfer() noexcept              { return transfer; }
    juce::Button& getTransferSoftKey() noexcept       { return *softKeys[0]; }
    juce::Button& getSmartCurveSoftKey (int i) noexcept { return *softKeys[(size_t) (1 + i)]; }

    /** The parameter an encoder sets on this page ("range", ... ; "keyHp", ...). */
    juce::String encoderParameter (int index) const;
    /** The cell's words (name, value) for encoder `index` (6: THRESHOLD). */
    std::pair<juce::String, juce::String> cellText (int index) const;
    int numGrLedsLit() const noexcept;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    class Face;
    class Screen;
    class SoftKey;

    void layoutFace();
    void setEncoderProportion (int index, float proportion);

    StudioGateStage& stage;
    std::unique_ptr<Face> face;
    float scale = 1.0f;
    Page page = Page::main;
    bool transferShown = true;
    int turning = -1;   // the encoder turning (its cell lights); 6 = THRESHOLD
    float grDb = 0.0f;

    std::array<std::unique_ptr<kit::RackKey>, 4> modeKeys;
    kit::RackKey lookAheadKey { "LOOK-AHEAD" }, onKey { "ON" }, sourceKey { juce::String (juce::CharPointer_UTF8 ("SOURCE \xe2\x96\xb8")) },
                 listenKey { "LISTEN" }, mainKey { "MAIN" }, keyPageKey { "KEY" }, peakKey { "PEAK" }, rmsKey { "RMS" }, linkKey { "LINK L/R" };
    std::array<std::unique_ptr<kit::RackEncoder>, 6> encoders;
    kit::RackEncoder threshold { true };
    std::array<std::unique_ptr<juce::Button>, 3> softKeys;   // Transfer, Smart curve: Gate, Expander
    GateDisplay display { GateDisplay::Style::rack };
    GateTransfer transfer;
    std::unique_ptr<Screen> screen;   // the screen's content, at 45 % while the block is off
    std::unique_ptr<juce::Component> insetPanel, softPanel;   // over the display: the transfer inset, the soft keys' box
    bool listening = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Rack)
};

} // namespace encore
