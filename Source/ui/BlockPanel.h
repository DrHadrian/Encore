// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "ui/kit/Chip.h"

#include <array>

#include "engine/core/Block.h"
#include "model/MidiMapping.h"
#include "ui/kit/AmpFaceView.h"
#include "ui/kit/FaultCard.h"
#include "ui/kit/StageBackdrop.h"
#include "ui/kit/GearPlaceholder.h"
#include "ui/kit/KnobView.h"
#include "ui/kit/Pane.h"

#include <optional>

namespace encore
{

class PedalEqStage;
class PedalGateStage;
class StudioGateStage;
namespace fxPresets { struct Target; }
class PresetLibrary;
class ShowSession;

/** The block stage (docs/design/SCREENS.md §4.3): the selected block as a
    piece of gear. The header shows whether the block is on (dot), what it
    is ("AMP · <model>"), its CPU and the file button ("Load amp...").
    Below, on a lit stage, the block's placeholder panel with a knob per
    parameter and a switch per on/off parameter, built automatically from
    the block's parameter list, the power LED (turns the block on and off)
    and, for the amp, the cab beside it. The whole panel shrinks to fit a
    small window; it never grows past its design size.

    Message thread only. It reads and writes the block's atomics, so it never
    waits on the audio thread.
*/
class BlockPanel final : public kit::Pane,
                         public juce::TooltipClient
{
public:
    explicit BlockPanel (Block& blockToEdit);
    ~BlockPanel() override;

    /** Optional activity light (e.g. "gate open"). */
    void setStatusLight (juce::String text, std::function<bool()> isLit);

    /** Shows this cab beside the amp (the block after it); clicking it calls onCabClicked. */
    void setCabBeside (const Block* cab);
    std::function<void()> onCabClicked;

    /** Called after any change made in this panel (knob, switch, on/off, file). */
    std::function<void()> onEdited;

    /** Where the file chooser opens, and what to do after a successful load. */
    std::function<juce::File()> getBrowseFolder;
    std::function<void (const juce::File&)> onFileLoaded;

    /** Expression pedals: which pedal moves a knob (0 = none), and what to do
        when one is chosen from the knob's right-click menu. */
    std::function<int (const juce::String& paramId)> getExpressionPedal;
    std::function<void (const juce::String& paramId, int pedal)> onExpressionChosen;

    /** Plugin blocks: "Open plugin window..." in the header (and on the fault card). */
    std::function<void()> onOpenPluginWindow;

    /** Plugin blocks switched off: "Turn back on" / "Load again" on the fault card. */
    std::function<void()> onTurnPluginBackOn;

    /** Amp blocks (design/AMP-BUILDER.md §4): the amp's face in place of the
        placeholder, its driving knobs and switches bound to the block's
        parameters. An amp block without an amp of its own shows Encore Gold 30
        (set when the panel is made). */
    void setAmpFace (const AmpPreset&);
    kit::AmpFaceView* getAmpFace() const noexcept;

    /** FX Units (U1, fx-g7-README §4-5): the block header's Preset ▾ with its
        menu and dialogs, A | B, and (the G7) the Curve toggle, done through
        the session on the block at `blockIndex` of the active patch and this
        computer's preset library. Whether the curve shows is per computer:
        `curveShown` asks, `setCurveShown` keeps the choice. Not called for
        other blocks. */
    void setFxUnit (ShowSession&, int blockIndex, PresetLibrary&,
                    std::function<bool()> curveShown, std::function<void (bool)> setCurveShown);

    /** The G7's block stage, if this block is a Pedal EQ (tests). */
    PedalEqStage* getPedalEqStage() const noexcept { return pedalEq.get(); }

    /** The S2's block stage, if this block is a Pedal Gate (tests). */
    PedalGateStage* getPedalGateStage() const noexcept { return pedalGate.get(); }
    StudioGateStage* getStudioGateStage() const noexcept { return studioGate.get(); }

    /** The FX header's buttons (tests): Preset, A, B, Curve. */
    juce::TextButton* getPresetButton() noexcept { return fx != nullptr ? &presetButton : nullptr; }
    juce::TextButton* getAButton() noexcept { return fx != nullptr ? &aButton : nullptr; }
    juce::TextButton* getBButton() noexcept { return fx != nullptr ? &bButton : nullptr; }
    juce::TextButton* getCurveButton() noexcept { return pedalEq != nullptr || pedalGate != nullptr ? &curveButton : nullptr; }
    juce::TextButton* getLookButton (bool rack) noexcept { return studioGate != nullptr ? (rack ? &lookRackButton : &lookDisplayButton) : nullptr; }

    /** The preset menu as it would open now, and its highlighted item (tests). */
    juce::PopupMenu buildPresetMenu (int& highlightId);

    /** The expression pedal menu for a parameter, aimed at `target` (a knob,
        a G7 fader or curve point). */
    void showExpressionMenu (const juce::String& paramId, juce::Component& target);
    void showKeyMenu (juce::Component& target);   // the X4's key

    /** Whether the patch's blocks add more latency than this computer's limit
        (the X4's Look-ahead chip turns amber). */
    std::function<bool()> isLatencyOverLimit;

    /** This computer's audio inputs for the X4's key menu: the name the show
        stores, and the device's channel name ("Mic/Inst"; "" = none). */
    std::function<std::vector<std::pair<juce::String, juce::String>>()> getAudioInputs;

    /** The X4's key as the menu and the field name it ("Input 2 (Mic/Inst)", "Overdrive"). */
    juce::String keyDisplayName() const;

    /** Opens the chooser for the block's file (the header's file button; the
        inspector's Load capture…). */
    void chooseFile();

    /** Loads a file into the block as if picked in the chooser. */
    void loadFile (const juce::File& file);

    /** Call from a UI timer: syncs controls changed elsewhere (MIDI), CPU and file info. */
    void refresh();

    Block& getBlock() const noexcept { return block; }

    /** The scale the gear is drawn at (1 = design size), for tests. */
    float getGearScale() const noexcept { return gearScale; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    /** An FX Unit's header: the capture's info over the label, the chip's
        meaning over NOT HERE / OFF (fx-g7-README §7). */
    juce::String getTooltip() override;
    void resized() override;

private:
    struct Control
    {
        explicit Control (Parameter& p) : parameter (p) {}

        Parameter& parameter;
        bool isSwitch = false;
        juce::Slider* faceKnob = nullptr;     // on an amp face: the knob that drives it (owned by the face)
        juce::Button* faceSwitch = nullptr;   // ... or the switch
        std::unique_ptr<kit::KnobView> knob;
        std::unique_ptr<kit::GearToggle> toggle;
        int shownPedal = -1;
    };

    /** Right-click on a knob: the expression pedal menu. */
    struct KnobMenu final : public juce::MouseListener
    {
        KnobMenu (BlockPanel& p, Control& c) : panel (p), control (c) {}
        void mouseDown (const juce::MouseEvent& e) override;

        BlockPanel& panel;
        Control& control;
    };

    class Gear;
    class CabColumn;

    struct FxContext
    {
        ShowSession& session;
        int blockIndex;
        PresetLibrary& library;
        std::function<bool()> curveShown;
        std::function<void (bool)> setCurveShown;
    };

    void showPresetMenu();
    fxPresets::Target presetTarget();
    void showABMenu (juce::Component& target);
    void updateFxHeader();
    void layOutFxHeader (juce::Rectangle<int> header);
    /** The FX header's chips after its label: NOT HERE or OFF; the X4's Look-ahead
        (amber over this computer's limit); a gate's link problem ("Link: leader off"). */
    struct HeaderChip
    {
        juce::String text, tooltip;
        kit::ChipStyle style = kit::ChipStyle::amber;
        bool operator== (const HeaderChip&) const = default;
    };
    std::vector<HeaderChip> fxChips() const;
    float fxChipsWidth() const;
    bool isFxUnit() const noexcept;

    void setLoading (bool isLoading);
    void updateHeader();
    juce::uint32 headerDot() const;
    void layOutGear();
    void updateFaultCard();
    juce::String headerLabel() const;

    Block& block;
    juce::TextButton loadButton;
    std::vector<std::unique_ptr<Control>> controls;
    std::vector<std::unique_ptr<KnobMenu>> knobMenus;
    std::unique_ptr<Gear> gear;
    std::unique_ptr<PedalEqStage> pedalEq;   // the G7's curve and pedal (in place of the gear)
    std::unique_ptr<PedalGateStage> pedalGate;   // the S2's display and pedal
    std::unique_ptr<StudioGateStage> studioGate; // the X4's Display look
    std::unique_ptr<FxContext> fx;
    juce::TextButton presetButton, aButton, bButton, curveButton;
    juce::TextButton lookDisplayButton, lookRackButton;   // the X4's Look: Display | Rack
    juce::String shownPresetText;
    std::vector<HeaderChip> shownChips;
    juce::Rectangle<int> cpuArea;            // the FX header's CPU text (drawn here, not by the pane)
    int separatorXPos = 0;
    std::vector<juce::Rectangle<int>> chipAreas;   // the FX header's chips (their tooltips)
    bool shownB = false;
    std::unique_ptr<CabColumn> cabColumn;
    float gearScale = 1.0f;

    std::unique_ptr<juce::FileChooser> chooser;
    bool loading = false;
    bool shownProblem = false;   // a plugin not loaded or switched off by the guard
    int shownFault = -1;         // the fault the card shows (-1: none yet)
    juce::String shownFile, shownInfo, shownCpu;

    juce::String statusLabel, statusLabelCaps;
    std::function<bool()> statusLit;
    bool statusWasLit = false;
    std::array<float, 4> shownMerge { -1.0e9f, -1.0e9f, -1.0e9f, -1.0e9f };   // the merge's level A, pan A, level B, pan B

    // The lit stage behind the gear, drawn once per size and screen scale.
    kit::StageBackdrop backdrop;

    JUCE_DECLARE_WEAK_REFERENCEABLE (BlockPanel)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlockPanel)
};

} // namespace encore
