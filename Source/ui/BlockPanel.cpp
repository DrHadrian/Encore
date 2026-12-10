// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/BlockPanel.h"

#include "engine/blocks/PluginBlock.h"

#include "engine/blocks/CabIrBlock.h"
#include "engine/blocks/NamAmpBlock.h"
#include "engine/blocks/PedalEqBlock.h"
#include "engine/blocks/PedalGateBlock.h"
#include "engine/blocks/StudioGateBlock.h"
#include "engine/blocks/SplitBlocks.h"
#include "session/PresetLibrary.h"
#include "session/ShowSession.h"
#include "ui/ChainStrip.h"
#include "ui/FxPresets.h"
#include "ui/PedalEqStage.h"
#include "ui/PedalGateStage.h"
#include "ui/StudioGateStage.h"
#include "session/BlockNames.h"
#include "ui/kit/AmpTemplates.h"
#include "ui/kit/Chip.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreLookAndFeel.h"
#include "ui/theme/Paint.h"

namespace encore
{

using namespace theme;

namespace
{
    bool isOnOffParameter (const Parameter& p)
    {
        const auto& r = p.getSpec().range;
        return juce::approximatelyEqual (r.start, 0.0f) && juce::approximatelyEqual (r.end, 1.0f)
            && juce::approximatelyEqual (r.interval, 1.0f);
    }

    bool isAmp (const Block& b)  { return b.getTypeId() == NamAmpBlock::typeId; }

    /** An FX Unit's BlockType (its plain name and model), or null. */
    const BlockType* fxType (const Block& b)
    {
        for (const auto& t : getBlockTypes())
            if (t.id == b.getTypeId() && t.newModule && t.model.isNotEmpty())
                return &t;

        return nullptr;
    }

    constexpr int fxHeaderGap = 6;                          // between the FX header's buttons (target fx-g7-on)
    constexpr int fxChipGap = 8;                            // label to NOT HERE / OFF (fx-g7-off)
    constexpr int fxChipH = 16;                             // the header chip (fx-g7-off)
    constexpr int fxLabelMaxW = 330;                        // a long capture name: one line, "…" (fx-g7-long-names)
    constexpr int fxCpuSlotW = 49;                          // "0.6% CPU" (fx-g7-on: 49.4)
    constexpr int fxSegmentW = 23;                          // A and B: 22 inside, sharing a 1 px border (46 the pair)
    constexpr juce::uint32 fxHeaderSeparator = 0xff3A3A3F;  // 1 x 14 before the CPU text
    bool isMerge (const Block& b) { return b.getTypeId() == MergeBlock::typeId; }

    const juce::String& middot()
    {
        static const juce::String text (juce::CharPointer_UTF8 (" \xc2\xb7 "));   // " · "
        return text;
    }

    /** What the panel's box shows: the amp is the amp; every other block
        (the cab too, when it's the one selected) gets the 600 × 300 box
        with the same control strip. */
    kit::BlockInfo panelInfo (const Block& block)
    {
        auto info = ChainStrip::describe (block);

        if (isAmp (block))
        {
            info.kindLabel = "Amp" + middot() + "NAM capture";
        }
        else
        {
            if (block.getTypeId() == CabIrBlock::typeId)
                info.kindLabel = "Cab" + middot() + "IR";
            else if (isMerge (block))
                info.kindLabel = "Merge" + middot() + "paths A + B";
            else if (auto* plugin = dynamic_cast<const PluginBlock*> (&block))
                info.kindLabel = "Plugin" + middot() + (plugin->getPluginRef().format.isNotEmpty() ? plugin->getPluginRef().format
                                                                                                   : juce::String ("VST3"));

            info.shape = kit::BlockInfo::Shape::pedal;   // panel size: a block box with a strip
        }

        return info;
    }
}

//==============================================================================
/** The gear at design size: the placeholder box, and on its control strip
    the knobs, switches, power LED, group labels and status light. The block
    panel scales it to fit. */
class BlockPanel::Gear final : public juce::Component
{
public:
    explicit Gear (BlockPanel& p)
        : owner (p), box (kit::GearView::Size::panel, panelInfo (p.block)),
          plugin (dynamic_cast<const PluginBlock*> (&p.block))
    {
        setInterceptsMouseClicks (false, true);
        strip.setInterceptsMouseClicks (false, true);

        if (plugin != nullptr)
        {
            // The plugin plate: its own box (painted here), the parameters in a recessed panel.
            setSize (size::pluginPlateW, size::pluginPlateH);
            strip.setBounds (size::pluginPlatePadX, size::pluginPlatePanelTop, size::pluginPlateW - 2 * size::pluginPlatePadX,
                             size::pluginPlatePanelH);
            makePluginTexts();
            addChildComponent (card);
        }
        else
        {
            if (isMerge (p.block))
            {
                // PATH A · PATH B: a box of its own size, its label lower.
                setSize (size::mergePanelW, size::mergePanelH);
                box.setLabelBottom (size::mergeLabelBottom);
            }
            else
            {
                setSize (kit::GearView::idealBounds (kit::GearView::Size::panel, box.getBlock().shape).getWidth(),
                         kit::GearView::idealBounds (kit::GearView::Size::panel, box.getBlock().shape).getHeight());
            }

            box.setBounds (getLocalBounds());
            addAndMakeVisible (box);
            strip.setBounds (box.getControlArea());
        }

        addAndMakeVisible (strip);

        power.setOn (owner.block.isEnabled());
        power.onClick = [this]
        {
            owner.block.setEnabled (power.isOn());
            owner.updateHeader();
            box.setOn (power.isOn());

            if (owner.onEdited != nullptr)
                owner.onEdited();
        };
        // On the plate the LED sits top right, outside the panel. The merge
        // has none: it is never off (path B goes off at the split).
        if (plugin != nullptr)
            addAndMakeVisible (power);
        else if (! isMerge (owner.block))
            strip.addAndMakeVisible (power);
    }

    kit::GearPlaceholder& getBox() noexcept { return box; }
    kit::AmpFaceView* getFace() const noexcept { return face.get(); }

    /** An amp's face over the placeholder (which hides, with its strip). */
    void showFace (const AmpPreset& amp)
    {
        face = std::make_unique<kit::AmpFaceView> (amp);
        face->setOn (owner.block.isEnabled());
        face->onPowerClicked = [this]
        {
            owner.block.setEnabled (! owner.block.isEnabled());
            face->setOn (owner.block.isEnabled());
            power.setOn (owner.block.isEnabled());
            box.setOn (owner.block.isEnabled());
            owner.updateHeader();

            if (owner.onEdited != nullptr)
                owner.onEdited();
        };
        setSize (face->getWidth(), face->getHeight());
        face->setTopLeftPosition (0, 0);
        addAndMakeVisible (*face);
        box.setVisible (false);
        strip.setVisible (false);
    }
    kit::PowerLed& getPower() noexcept { return power; }
    juce::Component& getStrip() noexcept { return strip; }

    /** Columns: knobs (74), then on the right the switches, and the LED.
        The amp groups them: PREAMP (input) · EQ (bass, mid, treble) ·
        OUTPUT (level match, output, LED). */
    void layOut()
    {
        if (plugin != nullptr)
        {
            layOutPlugin();
            return;
        }

        if (isMerge (owner.block))
        {
            layOutMerge();
            return;
        }

        auto row = strip.getLocalBounds().withTrimmedTop (size::stripPadTop).withTrimmedBottom (size::stripPadBottom)
                       .reduced (size::stripPadX, 0);
        labelsRow = row.removeFromTop (size::groupLabelH);
        row.removeFromTop (size::groupLabelGap);

        std::vector<Control*> knobs, toggles;
        Control* output = nullptr;
        const auto amp = isAmp (owner.block);

        for (auto& c : owner.controls)
        {
            if (c->isSwitch)
                toggles.push_back (c.get());
            else if (amp && c->parameter.getSpec().id == "output")
                output = c.get();
            else
                knobs.push_back (c.get());
        }

        const auto knobH = kit::KnobView::idealBounds().getHeight();
        const auto toggleH = kit::GearToggle::idealBounds().getHeight();
        auto right = row;

        // Right to left: LED, the output knob (amp), the switches.
        // The LED's halo (54) is wider than its column (40): centred on it, top of the row.
        const auto ledColumn = right.removeFromRight (size::powerColumn);
        power.setBounds (juce::Rectangle<int> (size::ledHalo, size::ledHalo).withCentre ({ ledColumn.getCentreX(), ledColumn.getY() + size::ledHalo / 2 }));

        if (output != nullptr)
            output->knob->setBounds (right.removeFromRight (size::knobColumn).withHeight (knobH));

        for (auto it = toggles.rbegin(); it != toggles.rend(); ++it)
            (*it)->toggle->setBounds (right.removeFromRight (size::toggleColumn).withHeight (toggleH));

        // Knobs from the left; narrower columns when many (the EQ has seven).
        const auto columnW = knobs.empty() ? size::knobColumn
                                           : juce::jmin (size::knobColumn, right.getWidth() / (int) knobs.size());
        auto left = row.withRight (right.getRight());

        for (auto* c : knobs)
            c->knob->setBounds (left.removeFromLeft (columnW).withHeight (knobH));

        // Group labels (amp): PREAMP over the first column, OUTPUT over the
        // last 170 px, EQ between them (10 px in from both).
        groups.clear();

        if (amp && ! knobs.empty())
        {
            const auto first = knobs.front()->knob->getBounds();
            groups.push_back ({ labelsRow.withLeft (first.getX()).withWidth (first.getWidth()).toFloat(), "PREAMP", false });
            const auto outputArea = labelsRow.withLeft (labelsRow.getRight() - size::outputGroupW).toFloat();
            groups.push_back ({ labelsRow.toFloat().withLeft ((float) first.getRight()).withRight (outputArea.getX())
                                    .reduced ((float) size::groupLabelPadX, 0.0f), "EQ", true });
            groups.push_back ({ outputArea, "OUTPUT", true });

            for (auto& gr : groups)
                gr.width = kit::groupLabelWidth (gr.text);
        }

        repaint();
    }

    /** The merge: PATH A (level, pan) and PATH B, two knob columns each,
        centred on the strip; under each group its summary line. */
    void layOutMerge()
    {
        auto row = strip.getLocalBounds().withTrimmedTop (size::stripPadTop).withTrimmedBottom (size::stripPadBottom);
        labelsRow = row.removeFromTop (size::groupLabelH);
        row.removeFromTop (size::groupLabelGap);

        const auto groupW = 2 * size::knobColumn;
        auto x = strip.getWidth() / 2 - (2 * groupW + size::mergeGroupGap) / 2;
        const auto knobH = kit::KnobView::idealBounds().getHeight();
        groups.clear();
        mergeGroups.clear();

        for (const auto* path : { "A", "B" })
        {
            const auto level = juce::String (path) == "A" ? mergeParams::levelA : mergeParams::levelB;
            const auto pan = juce::String (path) == "A" ? mergeParams::panA : mergeParams::panB;
            auto column = x;

            for (const auto* id : { level, pan })
                for (auto& c : owner.controls)
                    if (! c->isSwitch && c->parameter.getSpec().id == id)
                    {
                        c->knob->setBounds (column, row.getY(), size::knobColumn, knobH);
                        column += size::knobColumn;
                    }

            Group gr { labelsRow.withX (x).withWidth (groupW).toFloat(), juce::String ("PATH ") + path, true };
            gr.width = kit::groupLabelWidth (gr.text);
            groups.push_back (gr);
            mergeGroups.push_back (juce::Rectangle<int> (x, 0, groupW, 0));
            x += groupW + size::mergeGroupGap;
        }

        repaint();
    }

    /** "A: 0.0 dB · L 100" under PATH A, the same for B (from refresh). */
    void setMergeLines (const juce::String& a, const juce::String& b)
    {
        if (a == mergeLines[0] && b == mergeLines[1])
            return;

        mergeLines[0] = a;
        mergeLines[1] = b;
        repaint();
    }

    /** The plate's parameters: four to a row, knob (or switch) centred in
        its column; the power LED top right. */
    void layOutPlugin()
    {
        const auto inner = strip.getLocalBounds().reduced (size::pluginPlatePanelPadX, 0).withTrimmedTop (size::pluginPlatePanelPadTop);
        const auto columnW = (float) inner.getWidth() / (float) size::pluginPlateColumns;
        const auto knob = kit::KnobView::idealBounds (true);
        const auto toggle = kit::GearToggle::idealBounds();

        for (size_t i = 0; i < owner.controls.size(); ++i)
        {
            auto& c = *owner.controls[i];
            const auto column = (int) i % size::pluginPlateColumns, row = (int) i / size::pluginPlateColumns;
            const auto x = inner.getX() + juce::roundToInt ((float) column * columnW);
            const auto cell = juce::Rectangle<int> (x, inner.getY() + row * size::pluginPlateRowPitch,
                                                    juce::roundToInt ((float) (column + 1) * columnW) - juce::roundToInt ((float) column * columnW),
                                                    size::pluginPlateRowPitch);

            if (c.isSwitch)
                c.toggle->setBounds (toggle.withCentre ({ cell.getCentreX(), cell.getY() + toggle.getHeight() / 2 }));
            else
                c.knob->setBounds (cell.withHeight (knob.getHeight()));
        }

        power.setBounds (juce::Rectangle<int> (size::ledHalo, size::ledHalo)
                             .withCentre ({ getWidth() - size::pluginPlatePadX - size::powerColumn / 2,
                                            size::pluginPlateNameTop + size::pluginPlateNameH / 2 }));
        layOutCard();
        repaint();
    }

    void makePluginTexts()
    {
        const auto& ref = plugin->getPluginRef();
        formatText = ref.format.isNotEmpty() ? ref.format : juce::String ("VST3");
        formatCaps = paint::caps (type::tagChip, formatText);
        nameText = ref.name.isNotEmpty() ? ref.name : owner.block.getName();

        juce::StringArray maker;

        if (ref.maker.isNotEmpty())
            maker.add (ref.maker);

        if (ref.version.isNotEmpty())
            maker.add ("v" + ref.version);

        makerText = maker.joinIntoString (middot());
        kindCaps = paint::caps (type::gearPanelKind, "Plugin" + middot() + formatText);

        const auto hidden = (int) owner.block.getParameters().size() - size::pluginPanelKnobs;
        moreText = hidden > 0 ? "+ " + juce::String (hidden) + " more in the plugin window" : juce::String();
        nameWidth = textWidth (font (type::plateName), nameText);
    }

    void paint (juce::Graphics& g) override
    {
        if (plugin == nullptr)
            return;

        // The plate: gear box gradient, 1 px border, inner top highlight; the recessed panel.
        if (dimmed)
            g.beginTransparencyLayer (size::pluginPlateDimmed);

        const auto r = getLocalBounds().toFloat();
        const auto radius = (float) size::gearRadius;
        g.setGradientFill (juce::ColourGradient::vertical (paint::c (colour::gearTop), 0.0f, paint::c (colour::gearBot), r.getBottom()));
        g.fillRoundedRectangle (r, radius);
        g.setColour (paint::c (colour::gearHighlight));
        paint::hline (g, radius, 1.0f, r.getWidth() - radius * 2.0f);
        g.setColour (paint::c (colour::gearBorder));
        g.drawRoundedRectangle (r.reduced (0.5f), radius - 0.5f, 1.0f);

        const auto panel = strip.getBounds().toFloat();
        g.setColour (paint::c (colour::gearStrip));
        g.fillRoundedRectangle (panel, (float) size::stripRadius);
        g.setColour (paint::c (colour::gearStripBorder));
        g.drawRoundedRectangle (panel.reduced (0.5f), (float) size::stripRadius - 0.5f, 1.0f);

        // VST3 · name · maker and version, on one line above the panel.
        auto x = (float) size::pluginPlatePadX;
        const auto chipW = kit::chipWidth (formatCaps);
        kit::paintChip (g, { x, (float) size::pluginPlateChipTop, chipW, (float) size::pluginPlateChipH }, formatCaps, kit::ChipStyle::plain);
        x += chipW + (float) size::pluginPlateTextGap;

        const auto right = (float) (getWidth() - size::pluginPlatePadX - size::powerColumn);
        const auto nameW = juce::jmin (nameWidth, right - x);
        paint::text (g, nameText, { x, (float) size::pluginPlateNameTop, nameW, (float) size::pluginPlateNameH }, type::plateName, colour::text);
        x += nameW + (float) size::pluginPlateTextGap;
        paint::text (g, makerText, { x, (float) size::pluginPlateNameTop, juce::jmax (0.0f, right - x), (float) size::pluginPlateNameH },
                     type::plateMaker, colour::textMuted);

        // Under the panel: what isn't here, and what it is.
        const auto foot = juce::Rectangle<float> ((float) size::pluginPlatePadX, (float) size::pluginPlateFootTop,
                                                  r.getWidth() - 2.0f * (float) size::pluginPlatePadX, (float) size::pluginPlateFootH);
        paint::text (g, kindCaps, foot, type::gearPanelKind, colour::gearLabel, juce::Justification::centredRight);
        paint::text (g, moreText, foot, type::plateMore, colour::textMuted);

        if (dimmed)
            g.endTransparencyLayer();
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (face != nullptr)
            return;   // an amp face has its own print

        const auto origin = strip.getPosition().toFloat();

        for (auto& gr : groups)
            kit::paintGroupLabel (g, gr.area + origin, gr.text, gr.width, gr.rules);

        // The merge: each group's summary under the strip.
        for (size_t i = 0; i < mergeGroups.size() && i < 2; ++i)
        {
            const auto r = juce::Rectangle<float> (origin.x + (float) mergeGroups[i].getX(), origin.y + (float) strip.getHeight() + (float) size::mergeLineGap,
                                                   (float) mergeGroups[i].getWidth(), (float) size::mergeLineH);
            paint::text (g, mergeLines[i], r, type::caption, colour::textTertiary, juce::Justification::centred);
        }

        // Status light (gate open): a small LED and its label, top left of the strip.
        if (owner.statusLit != nullptr)
        {
            auto r = (labelsRow.toFloat() + origin);
            const auto led = r.removeFromLeft ((float) size::statusLed).withSizeKeepingCentre ((float) size::statusLed, (float) size::statusLed);
            kit::paintLed (g, led, owner.statusWasLit, (float) size::statusLed / (float) size::pedalLed);
            r.removeFromLeft ((float) size::rowGap);
            paint::text (g, owner.statusLabelCaps, r, type::gearGroup, colour::gearGroupLabel);
        }
    }

private:
    struct Group
    {
        juce::Rectangle<float> area;
        juce::String text;
        bool rules = false;
        float width = 0.0f;
    };

    BlockPanel& owner;
    kit::GearPlaceholder box;
    std::unique_ptr<kit::AmpFaceView> face;
    const PluginBlock* plugin;
    juce::Component strip;
    kit::PowerLed power;
    juce::String formatText, formatCaps, nameText, makerText, kindCaps, moreText;
    float nameWidth = 0.0f;
    bool dimmed = false;

public:
    kit::FaultCard card;

    /** A plugin with a problem: the plate at 45 % under the card. */
    void setDimmed (bool shouldDim)
    {
        if (shouldDim == dimmed)
            return;

        dimmed = shouldDim;
        const auto alpha = dimmed ? size::pluginPlateDimmed : 1.0f;
        strip.setAlpha (alpha);
        power.setAlpha (alpha);
        card.setVisible (dimmed);
        card.toFront (false);   // over the knobs
        repaint();
    }

    void layOutCard()
    {
        const auto w = size::faultCardW;
        const auto body = juce::Rectangle<int> ((getWidth() - w) / 2, size::faultCardTop, w, card.getBodyHeight (w));
        card.setBounds (kit::FaultCard::boundsFor (body));
    }
    juce::Rectangle<int> labelsRow;
    std::vector<Group> groups;
    std::vector<juce::Rectangle<int>> mergeGroups;   // x and width of PATH A, PATH B
    juce::String mergeLines[2];
};

//==============================================================================
/** The cab beside the amp: its box, "Cab · <IR> (IR)" and what its knobs
    are; a click selects the cab block. */
class BlockPanel::CabColumn final : public juce::Component,
                                    public juce::SettableTooltipClient
{
public:
    CabColumn (BlockPanel& p, const Block& c)
        : owner (p), cab (c), box (kit::GearView::Size::panel, kit::BlockInfo { kit::BlockInfo::Shape::cab, "Cab" + middot() + "IR", c.getName(), {}, c.isEnabled() })
    {
        box.setBounds ((size::cabColumnW - size::cabPanelW) / 2, 0, size::cabPanelW, size::cabPanelH);
        addAndMakeVisible (box);
        setSize (size::cabColumnW, size::cabPanelH + size::cabCaptionGap + size::cabCaptionH + size::cabCaptionGap + size::cabHelpH);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Click to edit the cab");

        juce::StringArray names;

        for (auto& param : cab.getParameters())
            names.add (param->getSpec().name);

        help = names.joinIntoString (middot()) + juce::String (juce::CharPointer_UTF8 (" \xe2\x80\x94 ")) + "click the Cab block to edit";
        refresh();
    }

    void refresh()
    {
        const auto file = cab.getLoadedFile();
        const auto text = "Cab" + middot() + (file == juce::File() ? juce::String ("(none)") : file.getFileNameWithoutExtension() + " (IR)");

        if (text != caption)
        {
            caption = text;
            repaint();
        }

        box.setOn (cab.isEnabled());
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().withTrimmedTop ((float) (size::cabPanelH + size::cabCaptionGap));
        paint::text (g, caption, r.removeFromTop ((float) size::cabCaptionH), type::cabCaption, colour::cabCaption, juce::Justification::centred);
        r.removeFromTop ((float) size::cabCaptionGap);
        g.setFont (font (type::bodySmall));
        g.setColour (paint::c (colour::plusTile));
        g.drawFittedText (help, r.toNearestInt(), juce::Justification::centredTop, 2, 1.0f);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() && getLocalBounds().contains (e.getPosition()) && owner.onCabClicked != nullptr)
            owner.onCabClicked();
    }

private:
    BlockPanel& owner;
    const Block& cab;
    kit::GearPlaceholder box;
    juce::String caption, help;
};

//==============================================================================
BlockPanel::BlockPanel (Block& blockToEdit) : block (blockToEdit)
{
    setHeader (headerLabel());
    setHeaderColours (colour::stageHeaderTop, colour::stageHeaderBot);
    setTitle (block.getName());

    // A plugin can have hundreds of parameters: its first few are knobs
    // here, the rest are in its own window.
    const auto* plugin = dynamic_cast<const PluginBlock*> (&block);
    auto shown = 0;

    // The G7, the S2 and the X4 draw their own controls (faces, curve, display, knob row): no knobs.
    auto* g7 = dynamic_cast<PedalEqBlock*> (&block);
    auto* s2 = dynamic_cast<PedalGateBlock*> (&block);
    auto* x4 = dynamic_cast<StudioGateBlock*> (&block);

    for (auto& p : block.getParameters())
    {
        if (g7 != nullptr || s2 != nullptr || x4 != nullptr)
            break;

        if (plugin != nullptr && shown++ >= size::pluginPanelKnobs)
            break;

        auto control = std::make_unique<Control> (*p);
        const auto& spec = p->getSpec();
        auto* param = p.get();

        if (isOnOffParameter (*p))
        {
            // On/off parameters (level match, detect guitar) are switches, not knobs.
            control->isSwitch = true;
            control->toggle = std::make_unique<kit::GearToggle> (spec.name);
            auto& b = *control->toggle;
            b.setToggleState (p->getValue() >= 0.5f, juce::dontSendNotification);
            b.onClick = [this, param, &b]
            {
                param->setValue (b.getToggleState() ? 1.0f : 0.0f);

                if (onEdited != nullptr)
                    onEdited();
            };
        }
        else
        {
            const auto& r = spec.range;
            control->knob = std::make_unique<kit::KnobView>();
            auto& s = *control->knob;
            // The merge's knobs sit under PATH A / PATH B: "Level", "Pan".
            s.setLabel (isMerge (block) ? spec.name.upToLastOccurrenceOf (" ", false, false) : spec.name);
            s.setNormalisableRange ({ (double) r.start, (double) r.end, (double) r.interval, (double) r.skew, r.symmetricSkew });
            s.setValue (p->getValue(), juce::dontSendNotification);
            s.setDoubleClickReturnValue (true, spec.defaultValue);
            s.textFromValueFunction = [param] (double v) { return param->toText ((float) v); };
            s.valueFromTextFunction = [] (const juce::String& text) { return text.getDoubleValue(); };
            s.setPopupDisplayEnabled (true, false, nullptr);   // the value while dragging
            s.onValueChange = [this, param, &s]
            {
                param->setValue ((float) s.getValue());

                if (onEdited != nullptr)
                    onEdited();
            };
            s.setTooltip ("Right-click to assign an expression pedal");
            s.setShowsValue (plugin != nullptr);   // the plugin's own text under its name

            auto& menu = knobMenus.emplace_back (std::make_unique<KnobMenu> (*this, *control));
            s.addMouseListener (menu.get(), false);
        }

        controls.push_back (std::move (control));
    }

    gear = std::make_unique<Gear> (*this);

    for (auto& c : controls)
        gear->getStrip().addAndMakeVisible (c->isSwitch ? static_cast<juce::Component*> (c->toggle.get()) : c->knob.get());

    addAndMakeVisible (*gear);

    if (auto* slot = block.getFileSlot())
    {
        setVariant (loadButton, Variant::small);
        loadButton.setButtonText (slot->buttonText);
        loadButton.onClick = [this] { chooseFile(); };
        addAndMakeVisible (loadButton);
    }
    else if (plugin != nullptr)
    {
        // The header button opens the plugin's own window instead.
        setVariant (loadButton, Variant::small);
        loadButton.setButtonText (juce::String (juce::CharPointer_UTF8 ("Open plugin window\xe2\x80\xa6")));
        setButtonIcon (loadButton, Icon::window, (float) size::smallButtonIcon, false);
        loadButton.setTooltip ("The plugin's own controls, in a window of their own");
        loadButton.onClick = [this]
        {
            if (onOpenPluginWindow != nullptr)
                onOpenPluginWindow();
        };
        addAndMakeVisible (loadButton);

        gear->card.getSecondaryButton().onClick = loadButton.onClick;
        gear->card.getPrimaryButton().onClick = [this]
        {
            // Turning it back on may rebuild the patch (and this panel): after the click.
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<BlockPanel> (this)]
            {
                if (safe != nullptr && safe->onTurnPluginBackOn != nullptr)
                    safe->onTurnPluginBackOn();
            });
        };
    }

    // Amps show a face (an amp of their own, or Encore Gold 30): no placeholder.
    if (isAmp (block))
        setAmpFace (kit::ampTemplates::defaultFace());

    // The G7: its curve and pedal in place of the gear (fx-g7-README §4).
    if (g7 != nullptr)
    {
        gear->setVisible (false);
        pedalEq = std::make_unique<PedalEqStage> (*g7);
        pedalEq->getExpressionPedal = [this] (const juce::String& id) { return getExpressionPedal != nullptr ? getExpressionPedal (id) : 0; };
        pedalEq->onExpressionMenu = [this] (const juce::String& id, juce::Component& target) { showExpressionMenu (id, target); };
        pedalEq->onEdited = [this]
        {
            updateFxHeader();

            if (onEdited != nullptr)
                onEdited();
        };
        pedalEq->onPowerToggled = [this] { updateHeader(); };
        addAndMakeVisible (*pedalEq);
    }

    // The S2: its display and pedal in place of the gear (fx-gates-README §4).
    if (s2 != nullptr)
    {
        gear->setVisible (false);
        pedalGate = std::make_unique<PedalGateStage> (*s2);
        pedalGate->getExpressionPedal = [this] (const juce::String& id) { return getExpressionPedal != nullptr ? getExpressionPedal (id) : 0; };
        pedalGate->onExpressionMenu = [this] (const juce::String& id, juce::Component& target) { showExpressionMenu (id, target); };
        pedalGate->onEdited = [this]
        {
            updateFxHeader();

            if (onEdited != nullptr)
                onEdited();
        };
        pedalGate->onPowerToggled = [this] { updateHeader(); };
        addAndMakeVisible (*pedalGate);
    }

    // The X4, look Display: its mode row, display and knob row in place of the gear (README §4).
    if (x4 != nullptr)
    {
        gear->setVisible (false);
        studioGate = std::make_unique<StudioGateStage> (*x4);
        studioGate->getExpressionPedal = [this] (const juce::String& id) { return getExpressionPedal != nullptr ? getExpressionPedal (id) : 0; };
        studioGate->onExpressionMenu = [this] (const juce::String& id, juce::Component& target) { showExpressionMenu (id, target); };
        studioGate->onKeyMenu = [this] (juce::Component& target) { showKeyMenu (target); };
        studioGate->onPowerToggled = [this] { updateHeader(); };
        studioGate->onEdited = [this]
        {
            updateHeader();

            if (onEdited != nullptr)
                onEdited();
        };
        addAndMakeVisible (*studioGate);
    }

    refresh();
}

BlockPanel::~BlockPanel()
{
    for (auto& menu : knobMenus)
    {
        if (menu->control.knob != nullptr)
            menu->control.knob->removeMouseListener (menu.get());

        if (menu->control.faceKnob != nullptr)
            menu->control.faceKnob->removeMouseListener (menu.get());
    }
}

kit::AmpFaceView* BlockPanel::getAmpFace() const noexcept
{
    return gear != nullptr ? gear->getFace() : nullptr;
}

void BlockPanel::setAmpFace (const AmpPreset& amp)
{
    if (! isAmp (block))
        return;

    // The old face's controls go with it.
    for (auto& menu : knobMenus)
        if (menu->control.faceKnob != nullptr)
            menu->control.faceKnob->removeMouseListener (menu.get());

    for (auto& c : controls)
    {
        c->faceKnob = nullptr;
        c->faceSwitch = nullptr;
    }

    gear->showFace (amp);
    auto* face = gear->getFace();

    // Bind the face's driving controls to the block's parameters, as the knobs and switches are.
    for (auto& c : controls)
    {
        auto* param = &c->parameter;
        const auto& spec = param->getSpec();

        if (auto* s = face->findKnob (spec.id); s != nullptr && ! c->isSwitch)
        {
            const auto& r = spec.range;
            c->faceKnob = s;
            s->setNormalisableRange ({ (double) r.start, (double) r.end, (double) r.interval, (double) r.skew, r.symmetricSkew });
            s->setValue (param->getValue(), juce::dontSendNotification);
            s->setDoubleClickReturnValue (true, spec.defaultValue);
            s->textFromValueFunction = [param] (double v) { return param->toText ((float) v); };
            s->valueFromTextFunction = [] (const juce::String& text) { return text.getDoubleValue(); };
            s->setPopupDisplayEnabled (true, false, nullptr);   // the value while dragging
            s->onValueChange = [this, param, s]
            {
                param->setValue ((float) s->getValue());

                if (onEdited != nullptr)
                    onEdited();
            };
            s->setTooltip (spec.name + ". Right-click to assign an expression pedal");

            if (c->shownPedal > 0)
                face->setChip (spec.id, "EXP " + juce::String (c->shownPedal));   // the new face shows it too

            auto& menu = knobMenus.emplace_back (std::make_unique<KnobMenu> (*this, *c));
            s->addMouseListener (menu.get(), false);
        }
        else if (auto* b = face->findSwitch (spec.id); b != nullptr && c->isSwitch)
        {
            c->faceSwitch = b;
            b->setToggleState (param->getValue() >= 0.5f, juce::dontSendNotification);
            b->setTooltip (spec.name);
            b->onClick = [this, param, b]
            {
                param->setValue (b->getToggleState() ? 1.0f : 0.0f);

                if (onEdited != nullptr)
                    onEdited();
            };
        }
    }

    face->syncKnobs();
    resized();
}

void BlockPanel::KnobMenu::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;

    panel.showExpressionMenu (control.parameter.getSpec().id, control.faceKnob != nullptr ? static_cast<juce::Component&> (*control.faceKnob)
                                                                                          : static_cast<juce::Component&> (*control.knob));
}

void BlockPanel::showExpressionMenu (const juce::String& id, juce::Component& target)
{
    if (onExpressionChosen == nullptr)
        return;

    const auto* parameter = block.findParameter (id);
    const auto current = getExpressionPedal != nullptr ? getExpressionPedal (id) : 0;
    juce::Component::SafePointer<BlockPanel> safe (this);

    juce::PopupMenu pedals;

    for (int n = 0; n <= maxExpressionPedals; ++n)
        pedals.addItem (n == 0 ? juce::String ("None") : "Expression " + juce::String (n), true, n == current,
                        [safe, id, n]
        {
            // Rebuilds the patch (and this panel): call after the menu is gone.
            if (safe != nullptr && safe->onExpressionChosen != nullptr)
                safe->onExpressionChosen (id, n);
        });

    juce::PopupMenu menu;
    menu.addSectionHeader (parameter != nullptr ? parameter->getSpec().name : id);
    menu.addSubMenu ("Expression pedal (heel = min, toe = max)", pedals);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

juce::String BlockPanel::keyDisplayName() const
{
    auto* key = const_cast<Block&> (block).findParameter ("key");

    if (key == nullptr)
        return {};

    switch ((StudioGateBlock::Key) juce::roundToInt (key->getValue()))
    {
        case StudioGateBlock::Key::input:   return "Input";
        case StudioGateBlock::Key::guitar:  return "Guitar";
        case StudioGateBlock::Key::audioInput:
        {
            // The show's name, with the device's channel name in brackets where it differs (correction 5).
            const auto name = fx != nullptr ? fx->session.getBlockRef (fx->blockIndex, "keyInput") : juce::String();

            if (name.isEmpty())
                return "Audio input";

            if (getAudioInputs != nullptr)
                for (const auto& [show, device] : getAudioInputs())
                    if (show.equalsIgnoreCase (name) && device.isNotEmpty() && ! device.equalsIgnoreCase (show))
                        return name + " (" + device + ")";

            return name;
        }
        case StudioGateBlock::Key::block:
        {
            const auto id = fx != nullptr ? fx->session.getBlockRef (fx->blockIndex, "keyBlock") : juce::String();
            const auto* patch = fx != nullptr ? fx->session.getPatch (fx->session.getActivePatchId()) : nullptr;
            const auto name = patch != nullptr && id.isNotEmpty() ? blockNames::nameOf (*patch, id) : juce::String();
            return name.isNotEmpty() ? name : juce::String ("Block");
        }
    }

    return {};
}

void BlockPanel::showKeyMenu (juce::Component& target)
{
    // The X4's key (README §5): Input, Guitar · AUDIO INPUTS (this computer's, by the show's names,
    // the device's in brackets) · EARLIER BLOCKS (only blocks before this one, by type). Each pick is
    // one edit; the menu holds the patch and block it was opened for, and checks them before it acts.
    auto* key = block.findParameter ("key");

    if (key == nullptr || fx == nullptr)
        return;

    const auto current = (StudioGateBlock::Key) juce::roundToInt (key->getValue());
    const auto patchId = fx->session.getActivePatchId();
    const auto blockId = fx->session.getBlockId (fx->blockIndex);
    const auto currentInput = fx->session.getBlockRef (fx->blockIndex, "keyInput");
    const auto currentBlock = fx->session.getBlockRef (fx->blockIndex, "keyBlock");
    juce::Component::SafePointer<BlockPanel> safe (this);

    const auto pick = [safe, patchId, blockId] (StudioGateBlock::Key k, juce::String ref)
    {
        return [safe, patchId, blockId, k, ref]
        {
            // The edit rebuilds the patch, which replaces this panel: after the menu's callback.
            juce::MessageManager::callAsync ([safe, patchId, blockId, k, ref]
            {
                if (safe == nullptr || safe->fx == nullptr)
                    return;

                auto& session = safe->fx->session;

                // Still the same patch and block (the show may have changed under the menu).
                if (session.getActivePatchId() != patchId || session.getBlockId (safe->fx->blockIndex) != blockId)
                    return;

                const auto index = safe->fx->blockIndex;
                const auto onEdited = safe->onEdited;   // a copy: the panel may go with the rebuild

                if (session.setGateKey (index, (int) k, ref) && onEdited != nullptr)
                    onEdited();
            });
        };
    };

    juce::PopupMenu menu;
    juce::PopupMenu::Item input ("Input"), guitar ("Guitar");
    input.setTicked (current == StudioGateBlock::Key::input).setAction (pick (StudioGateBlock::Key::input, {}));
    guitar.setTicked (current == StudioGateBlock::Key::guitar).setAction (pick (StudioGateBlock::Key::guitar, {}));
    menu.addItem (input);
    menu.addItem (guitar);

    menu.addSeparator();
    menu.addSectionHeader ("Audio inputs");
    const auto inputs = getAudioInputs != nullptr ? getAudioInputs() : std::vector<std::pair<juce::String, juce::String>> {};

    for (const auto& [show, device] : inputs)
    {
        juce::PopupMenu::Item item (device.isNotEmpty() && ! device.equalsIgnoreCase (show) ? show + " (" + device + ")" : show);
        item.setTicked (current == StudioGateBlock::Key::audioInput && show.equalsIgnoreCase (currentInput)).setAction (pick (StudioGateBlock::Key::audioInput, show));
        menu.addItem (item);
    }

    if (inputs.empty())
        menu.addItem (juce::PopupMenu::Item ("No other inputs").setEnabled (false));

    menu.addSeparator();
    menu.addSectionHeader ("Earlier blocks");
    const auto* patch = fx->session.getPatch (patchId);
    const auto earlier = fx->session.earlierBlocks (fx->blockIndex);

    for (const auto& id : earlier)
    {
        juce::PopupMenu::Item item (patch != nullptr ? blockNames::nameOf (*patch, id) : id);
        item.setTicked (current == StudioGateBlock::Key::block && id == currentBlock).setAction (pick (StudioGateBlock::Key::block, id));
        menu.addItem (item);
    }

    if (earlier.isEmpty())
        menu.addItem (juce::PopupMenu::Item ("No blocks before this one").setEnabled (false));

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target).withMinimumWidth (210));
}

void BlockPanel::setStatusLight (juce::String text, std::function<bool()> isLit)
{
    statusLabel = std::move (text);
    statusLabelCaps = statusLabel.toUpperCase();
    statusLit = std::move (isLit);
    gear->repaint();
}

void BlockPanel::setCabBeside (const Block* cab)
{
    cabColumn = nullptr;

    if (cab != nullptr)
    {
        cabColumn = std::make_unique<CabColumn> (*this, *cab);
        addAndMakeVisible (*cabColumn);
    }

    resized();
}

//==============================================================================
void BlockPanel::chooseFile()
{
    auto* slot = block.getFileSlot();

    if (slot == nullptr || loading)
        return;

    const auto start = getBrowseFolder != nullptr ? getBrowseFolder() : juce::File();
    chooser = std::make_unique<juce::FileChooser> (slot->buttonText.trimCharactersAtEnd ("."), start, slot->wildcard);

    juce::WeakReference<BlockPanel> weakThis (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [weakThis] (const juce::FileChooser& fc)
                          {
                              if (auto* self = weakThis.get())
                                  if (fc.getResult().existsAsFile())
                                      self->loadFile (fc.getResult());
                          });
}

void BlockPanel::loadFile (const juce::File& file)
{
    setLoading (true);

    juce::WeakReference<BlockPanel> weakThis (this);
    block.loadFileAsync (file, [weakThis, file] (juce::String error)
    {
        auto* self = weakThis.get();

        if (self == nullptr)
            return;

        self->setLoading (false);

        if (error.isNotEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Couldn't load " + file.getFileName(), error);
            return;
        }

        if (self->onFileLoaded != nullptr)
            self->onFileLoaded (file);

        if (self->onEdited != nullptr)
            self->onEdited();
    });
}

void BlockPanel::setLoading (bool isLoading)
{
    loading = isLoading;
    loadButton.setEnabled (! isLoading);
    shownFile.clear();   // force the header to update
    refresh();
}

//==============================================================================
juce::String BlockPanel::headerLabel() const
{
    // "AMP · <model>", "CAB · <IR>", "GATE · Noise gate", "EQ".
    // A plugin: "PLUGIN · VST3 · <name>".
    // The merge: "MERGE · paths A + B".
    const auto kind = dynamic_cast<const PluginBlock*> (&block) != nullptr || isMerge (block) ? panelInfo (block).kindLabel
                                                                                               : ChainStrip::describe (block).kindLabel;

    if (isMerge (block))
        return kind;

    // An FX Unit: "Pedal EQ · G7 · DSP only" or the capture's name (fx-g7-README §4).
    if (const auto* type = fxType (block))
    {
        auto label = type->displayName + middot() + type->model;

        // The X4: its mode ("Studio Gate · X4 · Gate", X4Edit).
        if (const auto* mode = dynamic_cast<const StudioGateBlock*> (&block) != nullptr ? const_cast<Block&> (block).findParameter ("mode") : nullptr)
            label << middot() << mode->toText (mode->getValue());

        if (block.getFileSlot() != nullptr)
            label << middot() << (shownFile == "(none)" ? juce::String ("DSP only") : shownFile);

        return label;
    }

    if (block.getFileSlot() != nullptr)
        return kind + middot() + shownFile;

    return block.getName() != kind ? kind + middot() + block.getName() : kind;
}

juce::uint32 BlockPanel::headerDot() const
{
    return shownProblem ? colour::amber : (block.isEnabled() ? colour::healthy : colour::dotOff);
}

void BlockPanel::updateHeader()
{
    // An FX Unit's header draws its CPU text itself, between its buttons.
    setHeader (headerLabel(), isFxUnit() ? juce::String() : shownCpu);
    setHeaderDot (headerDot());

    if (isFxUnit())
    {
        updateFxHeader();
        repaint (getHeaderBounds());
    }
}

void BlockPanel::refresh()
{
    for (auto& c : controls)
    {
        // "EXP 1" under a knob a pedal moves.
        if (! c->isSwitch && getExpressionPedal != nullptr)
        {
            const auto pedal = getExpressionPedal (c->parameter.getSpec().id);

            if (pedal != c->shownPedal)
            {
                c->shownPedal = pedal;
                c->knob->setChip (pedal > 0 ? "EXP " + juce::String (pedal) : juce::String());

                if (auto* face = c->faceKnob != nullptr ? gear->getFace() : nullptr)
                    face->setChip (c->parameter.getSpec().id, pedal > 0 ? "EXP " + juce::String (pedal) : juce::String());
            }
        }

        const auto value = c->parameter.getValue();

        // On an amp face (the knobs and switches above are hidden then).
        if (c->faceKnob != nullptr && ! c->faceKnob->isMouseButtonDown()
            && ! juce::approximatelyEqual ((float) c->faceKnob->getValue(), value))
        {
            c->faceKnob->setValue (value, juce::dontSendNotification);

            if (auto* face = gear->getFace())
                face->syncKnobs();
        }

        if (c->faceSwitch != nullptr && c->faceSwitch->getToggleState() != (value >= 0.5f))
            c->faceSwitch->setToggleState (value >= 0.5f, juce::dontSendNotification);

        if (c->isSwitch)
        {
            const auto on = value >= 0.5f;

            if (c->toggle->getToggleState() != on)
                c->toggle->setToggleState (on, juce::dontSendNotification);
        }
        else if (! c->knob->isMouseButtonDown() && ! juce::approximatelyEqual ((float) c->knob->getValue(), value))
        {
            c->knob->setValue (value, juce::dontSendNotification);
        }
    }

    if (gear->getPower().isOn() != block.isEnabled())
    {
        gear->getPower().setOn (block.isEnabled());
        gear->getBox().setOn (block.isEnabled());
    }

    if (auto* face = gear->getFace(); face != nullptr && face->isOn() != block.isEnabled())
        face->setOn (block.isEnabled());

    auto cpuText = block.isEnabled() ? juce::String (block.getCpuLoad() * 100.0, 1) + "% CPU" : juce::String();

    if (block.getFileSlot() != nullptr)
    {
        const auto file = block.getLoadedFile();
        // (An FX Unit whose capture isn't here says DSP only, with NOT HERE: fx-g7-capture-missing.)
        const auto name = loading ? juce::String (juce::String (juce::CharPointer_UTF8 ("Loading\xe2\x80\xa6")))
                        : file != juce::File() ? file.getFileNameWithoutExtension()
                                               : juce::String ("(none)");
        const auto info = loading ? juce::String() : block.getLoadedFileInfo();

        if (name != shownFile || info != shownInfo)
        {
            shownFile = name;
            shownInfo = info;

            // Until the inspector shows them: the file and its info on the button.
            if (! isFxUnit())   // an FX Unit's says what it does; the info is the label's (getTooltip)
                loadButton.setTooltip (file == juce::File() ? info : file.getFullPathName() + (info.isNotEmpty() ? "\n" + info : juce::String()));
            shownCpu = cpuText;
            updateHeader();
        }
    }

    if (auto* plugin = dynamic_cast<PluginBlock*> (&block))
    {
        // Not loaded, or switched off by the crash guard: an amber dot, and
        // the window can't be opened.
        const auto problem = ! plugin->isLoaded() || plugin->getFault() != PluginBlock::Fault::none;
        loadButton.setEnabled (plugin->getInstance() != nullptr);   // never hasEditor() (see Inspector)

        if (problem)
            cpuText.clear();

        updateFaultCard();

        if (problem != shownProblem)
        {
            shownProblem = problem;
            shownCpu = cpuText;
            updateHeader();
        }
    }

    if (cpuText != shownCpu)
    {
        shownCpu = cpuText;
        updateHeader();
    }
    else
    {
        setHeaderDot (headerDot());
    }

    if (cabColumn != nullptr)
        cabColumn->refresh();

    if (pedalEq != nullptr)
        pedalEq->refresh();

    if (pedalGate != nullptr)
        pedalGate->refresh();

    if (studioGate != nullptr)
    {
        studioGate->setLookAheadOverLimit (isLatencyOverLimit != nullptr && isLatencyOverLimit());
        studioGate->refresh();
    }

    if (fx != nullptr)
        updateFxHeader();

    // The merge's summary lines, when a value moved.
    if (isMerge (block))
    {
        const auto* la = block.findParameter (mergeParams::levelA);
        const auto* pa = block.findParameter (mergeParams::panA);
        const auto* lb = block.findParameter (mergeParams::levelB);
        const auto* pb = block.findParameter (mergeParams::panB);

        if (la != nullptr && pa != nullptr && lb != nullptr && pb != nullptr)
        {
            const std::array<float, 4> values { la->getValue(), pa->getValue(), lb->getValue(), pb->getValue() };

            if (values != shownMerge)
            {
                shownMerge = values;
                gear->setMergeLines ("A: " + la->toText (values[0]) + middot() + pa->toText (values[1]),
                                     "B: " + lb->toText (values[2]) + middot() + pb->toText (values[3]));
            }
        }
    }

    if (statusLit != nullptr)
    {
        const auto lit = block.isEnabled() && statusLit();

        if (lit != statusWasLit)
        {
            statusWasLit = lit;
            gear->repaint();
        }
    }
}

void BlockPanel::updateFaultCard()
{
    auto* plugin = dynamic_cast<PluginBlock*> (&block);

    if (plugin == nullptr)
        return;

    // What the card says, by state; -1 = no problem. The words are the code's facts:
    // the guard's count, and a switched-off plugin passes the dry signal.
    const auto fault = ! plugin->isLoaded() ? 100 : (int) plugin->getFault();
    const auto canOpen = plugin->getInstance() != nullptr;
    const auto key = fault * 2 + (canOpen ? 1 : 0);

    if (key == shownFault)
        return;

    shownFault = key;

    if (fault == (int) PluginBlock::Fault::none)
    {
        gear->setDimmed (false);
        return;
    }

    static const juce::String dry = " The signal passes through it dry, so the show goes on.";
    juce::String lead = "Switched off:", rest, action;

    switch ((PluginBlock::Fault) fault)
    {
        case PluginBlock::Fault::crashed:
            rest = "it crashed.";
            action = "Load again";
            break;
        case PluginBlock::Fault::badOutput:
            rest = "it sent broken audio.";
            break;
        case PluginBlock::Fault::tooSlow:
            rest = "it took longer than the audio buffer " + juce::String (PluginBlock::overrunsBeforeSwitchingOff) + " times in a row.";
            break;
        case PluginBlock::Fault::crashedLastTime:
            rest = "it crashed Encore last time.";
            break;
        case PluginBlock::Fault::none:
            break;
    }

    if (fault == 100)
    {
        lead = "Not loaded:";
        rest = plugin->getLoadError().isNotEmpty() ? plugin->getLoadError() : juce::String ("it couldn't be loaded");

        if (! rest.endsWithChar ('.'))
            rest << ".";
    }
    else if (action.isEmpty() && plugin->canTurnBackOn())
    {
        action = "Turn back on";
    }

    gear->card.setMessage (lead, rest + dry);
    gear->card.setActions (action, canOpen ? juce::String (juce::String (juce::CharPointer_UTF8 ("Open plugin window\xe2\x80\xa6"))) : juce::String());
    gear->layOutCard();
    gear->setDimmed (true);
}

//==============================================================================
void BlockPanel::paint (juce::Graphics& g)
{
    Pane::paint (g);

    // The lit stage (kit::StageBackdrop).
    backdrop.paint (g, getContentBounds());
}

void BlockPanel::resized()
{
    Pane::resized();


    // Header: "6.9% CPU", then the file button (a plugin: its window) on the right.
    auto header = getHeaderBounds().withTrimmedRight (size::paneHeaderPadR);

    if (loadButton.isVisible())
    {
        const auto w = loadButton.getBestWidthForHeight (size::buttonSmallHeight);
        loadButton.setBounds (header.removeFromRight (w).withTrimmedTop ((header.getHeight() - size::buttonSmallHeight) / 2)
                                                        .withHeight (size::buttonSmallHeight + size::buttonDrop));
        setHeaderRightInset (w + size::outGap);
        header.removeFromRight (fxHeaderGap);
    }

    if (fx != nullptr)
        layOutFxHeader (header);

    layOutGear();

    if (pedalEq != nullptr)
        pedalEq->setBounds (getContentBounds());

    if (pedalGate != nullptr)
        pedalGate->setBounds (getContentBounds());

    if (studioGate != nullptr)
        studioGate->setBounds (getContentBounds());
}

void BlockPanel::layOutGear()
{
    gear->layOut();

    // Centred, standing on the bottom (padding 6 12 14), the cab 22 px to
    // the right; scaled down (never up) to fit.
    const auto area = getContentBounds().withTrimmedTop (size::stagePadTop).withTrimmedBottom (size::stagePadBottom)
                                        .reduced (size::stagePadX, 0);
    const auto groupW = gear->getWidth() + (cabColumn != nullptr ? size::cabGap + cabColumn->getWidth() : 0);
    const auto groupH = juce::jmax (gear->getHeight(), cabColumn != nullptr ? cabColumn->getHeight() : 0);

    gearScale = area.isEmpty() ? 0.0f : juce::jmin (1.0f, (float) area.getWidth() / (float) groupW, (float) area.getHeight() / (float) groupH);
    gearScale = juce::jmax (0.01f, gearScale);

    const auto left = (float) area.getX() + ((float) area.getWidth() - (float) groupW * gearScale) * 0.5f;
    auto bottom = (float) area.getBottom();

    // The plugin plate hangs 22 px under the stage header instead (as on the board).
    if (dynamic_cast<const PluginBlock*> (&block) != nullptr)
        bottom = juce::jmin (bottom, (float) (getContentBounds().getY() + size::pluginPlateTop) + (float) gear->getHeight() * gearScale);

    // So does the merge's box, 40 px under it.
    if (isMerge (block))
        bottom = juce::jmin (bottom, (float) (getContentBounds().getY() + size::mergePanelTop) + (float) gear->getHeight() * gearScale);

    gear->setTransform (juce::AffineTransform::scale (gearScale)
                            .translated (left, bottom - (float) gear->getHeight() * gearScale));

    if (cabColumn != nullptr)
        cabColumn->setTransform (juce::AffineTransform::scale (gearScale)
                                     .translated (left + (float) (gear->getWidth() + size::cabGap) * gearScale,
                                                  bottom - (float) cabColumn->getHeight() * gearScale));
}

} // namespace encore

//==============================================================================
// FX Units: the header's Preset ▾, A | B, Curve, CPU text and chips (U1).

namespace encore
{

bool BlockPanel::isFxUnit() const noexcept
{
    return fxType (block) != nullptr;
}

void BlockPanel::setFxUnit (ShowSession& session, int blockIndex, PresetLibrary& library,
                            std::function<bool()> curveShown, std::function<void (bool)> setCurveShown)
{
    if (! isFxUnit())
        return;

    fx = std::make_unique<FxContext> (FxContext { session, blockIndex, library, std::move (curveShown), std::move (setCurveShown) });

    for (auto* b : { &presetButton, &aButton, &bButton, &curveButton })
    {
        theme::setVariant (*b, theme::Variant::small);
        b->setWantsKeyboardFocus (true);
        addAndMakeVisible (*b);
    }

    theme::setButtonIcon (presetButton, theme::Icon::chevronDown, 9.0f, true);   // 9 px, 6 px after the text (fx-g7-on)
    presetButton.onClick = [this] { showPresetMenu(); };
    presetButton.setTitle ("Preset");

    aButton.setButtonText ("A");
    bButton.setButtonText ("B");
    theme::setSegment (aButton, theme::Segment::first);
    theme::setSegment (bButton, theme::Segment::last);
    theme::setLetterButton (aButton, true);   // 10.5 / 600 (fx-ab)
    theme::setLetterButton (bButton, true);
    aButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Play A \xc2\xb7 right-click to copy A to B or B to A")));
    bButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Play B \xc2\xb7 right-click to copy A to B or B to A")));
    aButton.setTitle ("A");
    bButton.setTitle ("B");

    for (auto* b : { &aButton, &bButton })
    {
        b->setClickingTogglesState (false);
        b->onClick = [this, b]
        {
            const auto wantB = b == &bButton;

            if (wantB != this->fx->session.isBPlaying (this->fx->blockIndex))
            {
                this->fx->session.switchAB (this->fx->blockIndex);
                refresh();
            }
        };
        b->addMouseListener (this, false);
    }

    // The X4's Look: Display | Rack (per computer: its view setting, on = Display; not an undo step).
    if (studioGate != nullptr)
    {
        lookDisplayButton.setButtonText ("Display");
        lookRackButton.setButtonText ("Rack");
        theme::setSegment (lookDisplayButton, theme::Segment::first);
        theme::setSegment (lookRackButton, theme::Segment::last);
        const auto tip = juce::String ("Look: Display or Rack. Encore remembers the last one on this computer.");

        for (auto* b : { &lookDisplayButton, &lookRackButton })
        {
            theme::setVariant (*b, theme::Variant::small);
            b->setWantsKeyboardFocus (true);
            b->setClickingTogglesState (false);
            b->setTooltip (tip);
            b->onClick = [this, b]
            {
                const auto display = b == &lookDisplayButton;
                studioGate->setLook (display ? StudioGateStage::Look::display : StudioGateStage::Look::rack);
                lookDisplayButton.setToggleState (display, juce::dontSendNotification);
                lookRackButton.setToggleState (! display, juce::dontSendNotification);

                if (this->fx->setCurveShown != nullptr)
                    this->fx->setCurveShown (display);
            };
            addAndMakeVisible (*b);
        }

        const auto display = this->fx->curveShown == nullptr || this->fx->curveShown();
        lookDisplayButton.setToggleState (display, juce::dontSendNotification);
        lookRackButton.setToggleState (! display, juce::dontSendNotification);
        studioGate->setLook (display ? StudioGateStage::Look::display : StudioGateStage::Look::rack);
        studioGate->getKeyName = [this] { return keyDisplayName(); };
        studioGate->refresh();
    }

    // The view toggle: the G7's Curve, the S2's Display (per computer, not an undo step).
    curveButton.setButtonText (pedalGate != nullptr ? "Display" : "Curve");
    curveButton.setClickingTogglesState (true);
    curveButton.setTooltip (pedalGate != nullptr ? "Show the gate display" : "Show the response curve");
    curveButton.setVisible (pedalEq != nullptr || pedalGate != nullptr);
    curveButton.onClick = [this]
    {
        const auto show = curveButton.getToggleState();

        if (pedalEq != nullptr)
            pedalEq->setCurveShown (show);

        if (pedalGate != nullptr)
            pedalGate->setDisplayShown (show);

        if (fx->setCurveShown != nullptr)
            fx->setCurveShown (show);
    };

    if (pedalEq != nullptr || pedalGate != nullptr)
    {
        const auto show = fx->curveShown == nullptr || fx->curveShown();
        curveButton.setToggleState (show, juce::dontSendNotification);

        if (pedalEq != nullptr)
            pedalEq->setCurveShown (show);

        if (pedalGate != nullptr)
            pedalGate->setDisplayShown (show);
    }

    // A gate follows a leader: its name (blocks named by type) and its playing block.
    if (pedalGate != nullptr || studioGate != nullptr)
    {
        const auto leaderId = [this]() -> juce::String { return fx->session.getBlockRef (fx->blockIndex, "linkTo"); };
        const auto leaderName = [this, leaderId]
        {
            const auto* patch = fx->session.getPatch (fx->session.getActivePatchId());
            const auto id = leaderId();
            return patch != nullptr && id.isNotEmpty() ? blockNames::nameOf (*patch, id) : juce::String();
        };
        const auto leader = [this, leaderId]() -> const GateBlock* { return dynamic_cast<const GateBlock*> (fx->session.findActiveBlock (leaderId())); };

        if (pedalGate != nullptr)
        {
            pedalGate->getLeaderName = leaderName;
            pedalGate->getLeader = leader;
            pedalGate->refresh();
        }

        if (studioGate != nullptr)
        {
            studioGate->getLeaderName = leaderName;
            studioGate->getLeader = leader;
            studioGate->refresh();
        }
    }

    // Load capture… stays the panel's file button.
    if (block.getFileSlot() != nullptr)
    {
        loadButton.setButtonText (juce::String (juce::CharPointer_UTF8 ("Load capture\xe2\x80\xa6")));
        loadButton.setTooltip ("Put a NAM capture of a real pedal's buffer/op-amp stage in front of the bands");
    }

    updateHeader();
    resized();
}

void BlockPanel::mouseDown (const juce::MouseEvent& e)
{
    // Right-click on A or B: the copy menu.
    if (fx != nullptr && e.mods.isPopupMenu() && (e.eventComponent == &aButton || e.eventComponent == &bButton))
        showABMenu (*e.eventComponent);
}

void BlockPanel::showABMenu (juce::Component& target)
{
    juce::Component::SafePointer<BlockPanel> safe (this);
    juce::PopupMenu menu;

    for (const auto aToB : { true, false })
        menu.addItem (aToB ? "Copy A to B" : "Copy B to A", [safe, aToB]
        {
            if (safe != nullptr && safe->fx != nullptr)
            {
                safe->fx->session.copyAB (safe->fx->blockIndex, aToB);
                safe->refresh();
            }
        });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

juce::PopupMenu BlockPanel::buildPresetMenu (int& highlightId)
{
    return fxPresets::buildMenu (fx->session, fx->blockIndex, block, fx->library, [] (fxPresets::Item) {}, highlightId);
}

fxPresets::Target BlockPanel::presetTarget()
{
    juce::Component::SafePointer<BlockPanel> safe (this);

    return { fx->session, fx->blockIndex, fx->library,
             [safe]() -> Block* { return safe != nullptr ? &safe->block : nullptr; },
             [safe]
             {
                 if (safe != nullptr)
                 {
                     safe->refresh();

                     if (safe->onEdited != nullptr)
                         safe->onEdited();
                 }
             } };
}

void BlockPanel::showPresetMenu()
{
    if (fx != nullptr)
        fxPresets::showMenu (presetButton, presetTarget());
}

std::vector<BlockPanel::HeaderChip> BlockPanel::fxChips() const
{
    std::vector<HeaderChip> chips;

    // NOT HERE: the show's capture isn't on this computer. OFF: asleep.
    if (block.getFileSlot() != nullptr && block.getRequestedFile().isNotEmpty() && block.getLoadedFile() == juce::File() && ! loading)
        chips.push_back ({ "NOT HERE", "Capture not on this computer: DSP only", kit::ChipStyle::amber });
    else if (! block.isEnabled())
        chips.push_back ({ "OFF", "This block is off (asleep): it passes the signal through and uses no CPU", kit::ChipStyle::off });

    if (const auto* gate = dynamic_cast<const GateBlock*> (&block))
    {
        // The X4's look-ahead: the latency it adds, amber only over this computer's limit (README §5).
        if (auto* x4 = dynamic_cast<StudioGateBlock*> (const_cast<Block*> (&block));
            x4 != nullptr && block.isEnabled() && gate->getLinkState() != GateBlock::LinkState::following
            && gate->getLinkState() != GateBlock::LinkState::leaderOff
            && x4->findParameter ("lookahead")->getValue() >= 0.5f)
        {
            const auto over = isLatencyOverLimit != nullptr && isLatencyOverLimit();
            chips.push_back ({ "Look-ahead" + middot() + StudioGateStage::valueText (*x4->findParameter ("lookaheadTime"), x4->findParameter ("lookaheadTime")->getValue()),
                               over ? juce::String (juce::CharPointer_UTF8 ("Look-ahead adds this much latency, and this patch is now over the limit on this computer (Settings \xe2\x80\xba Audio)"))
                                    : juce::String ("Look-ahead adds this much latency; amber only when the patch goes over the limit"),
                               over ? kit::ChipStyle::amber : kit::ChipStyle::off });
        }

        // A link problem, in the code's words (README §5).
        if (const auto info = gate->getLinkInfo(); info.isNotEmpty())
        {
            auto tip = info;

            if (gate->getLinkState() == GateBlock::LinkState::leaderOff && fx != nullptr)
            {
                const auto* patch = fx->session.getPatch (fx->session.getActivePatchId());
                const auto leaderId = fx->session.getBlockRef (fx->blockIndex, "linkTo");
                const auto leader = patch != nullptr && leaderId.isNotEmpty() ? blockNames::nameOf (*patch, leaderId) : juce::String ("The leader");
                tip = leader + " is off, so this gate uses its own detector with the last shared Threshold.";
            }

            chips.push_back ({ info, tip, kit::ChipStyle::amber });
        }
    }

    return chips;
}

float BlockPanel::fxChipsWidth() const
{
    float w = 0.0f;

    for (const auto& c : shownChips)
        w += std::ceil (kit::chipWidth (c.text)) + (float) fxChipGap;

    return w;
}

void BlockPanel::updateFxHeader()
{
    if (fx == nullptr)
        return;

    const auto text = fxPresets::buttonText (fx->session, fx->blockIndex, block);
    const auto b = fx->session.isBPlaying (fx->blockIndex);
    const auto chips = fxChips();

    if (text != shownPresetText)
    {
        shownPresetText = text;
        presetButton.setButtonText (text);
        presetButton.setTooltip (text);
        resized();
    }

    if (b != shownB || aButton.getToggleState() == b)   // (first time: both untoggled)
    {
        shownB = b;
        aButton.setToggleState (! b, juce::dontSendNotification);
        bButton.setToggleState (b, juce::dontSendNotification);
    }

    if (chips != shownChips)
    {
        shownChips = chips;
        resized();   // the label makes room for the chips
        repaint (getHeaderBounds());
    }
}

void BlockPanel::layOutFxHeader (juce::Rectangle<int> header)
{
    // Right to left (target fx-g7-on): [Load capture…] 6 [CPU] 6 | 6 [Curve] 8 [A|B] 6 [Preset ▾].
    // `header` ends where the file button (and its 6 px) begin.
    const auto h = size::buttonSmallHeight;
    const auto top = header.getY() + (header.getHeight() - h) / 2;
    // The CPU text's room is steady, so the buttons don't move as the figure
    // changes: the board's 49 for "0.6% CPU", more only for a wider text (right-aligned).
    const auto cpuTextW = shownCpu.isEmpty() ? 0.0f : textWidth (font (type::paneHeaderNote), shownCpu);
    const auto cpuW = shownCpu.isEmpty() ? 0 : cpuTextW <= (float) fxCpuSlotW + 1.5f ? fxCpuSlotW : (int) std::ceil (cpuTextW);

    cpuArea = header.removeFromRight (cpuW).withY (header.getY()).withHeight (header.getHeight());
    separatorXPos = -1;

    // The separator only goes with the CPU text (fx-g7-off: neither when off).
    if (cpuW > 0)
    {
        header.removeFromRight (fxHeaderGap + 1);
        separatorXPos = header.getRight();
        header.removeFromRight (fxHeaderGap);
    }

    if (curveButton.isVisible())
    {
        const auto w = curveButton.getBestWidthForHeight (h);
        curveButton.setBounds (header.removeFromRight (w).getX(), top, w, h + size::buttonDrop);
        header.removeFromRight (fxHeaderGap);
    }

    // The pair's border sits round its 18 px buttons: 20 high, from a px above (fx-ab, fx-g7-on).
    bButton.setBounds (header.removeFromRight (fxSegmentW).getX(), top - 1, fxSegmentW, h + 2);
    aButton.setBounds (header.removeFromRight (fxSegmentW).getX(), top - 1, fxSegmentW, h + 2);
    header.removeFromRight (fxHeaderGap);

    // The X4's Look pair (Preset ▾ · Display | Rack · A | B): its border round its 18 px buttons, as A | B.
    if (lookRackButton.isVisible())
    {
        const auto rw = lookRackButton.getBestWidthForHeight (h), dw = lookDisplayButton.getBestWidthForHeight (h);
        lookRackButton.setBounds (header.removeFromRight (rw).getX(), top - 1, rw, h + 2);
        lookDisplayButton.setBounds (header.removeFromRight (dw).getX(), top - 1, dw, h + 2);
        header.removeFromRight (fxHeaderGap);
    }

    const auto w = presetButton.getBestWidthForHeight (h);
    presetButton.setBounds (header.removeFromRight (w).getX(), top, w, h + size::buttonDrop);

    // The label (and its chip) stop before the Preset button; a long one at
    // 330 px, with "…" (fx-g7-long-names).
    const auto chipRoom = (int) fxChipsWidth();
    const auto labelLeft = getHeaderBounds().getX() + size::paneHeaderPadL + size::headerDot + size::rowGap;
    const auto labelRight = juce::jmin (presetButton.getX() - fxHeaderGap - chipRoom, labelLeft + fxLabelMaxW);
    setHeaderRightInset (getHeaderBounds().getRight() - size::paneHeaderPadR - labelRight);
}

void BlockPanel::paintOverChildren (juce::Graphics& g)
{
    if (fx == nullptr)
        return;

    const auto header = getHeaderBounds();

    // The separator: 1 × 14, centred in the header.
    if (separatorXPos >= 0)
    {
        g.setColour (paint::c (fxHeaderSeparator));
        g.fillRect (separatorXPos, header.getCentreY() - 7, 1, 14);
    }

    if (shownCpu.isNotEmpty())
        paint::text (g, shownCpu, cpuArea.toFloat(), type::paneHeaderNote, colour::textMuted, juce::Justification::centredRight);

    // The chips (NOT HERE / OFF, Look-ahead, a link problem), 10 px after the label (which the pane draws).
    chipAreas.clear();

    if (! shownChips.empty())
    {
        const auto labelLeft = (float) (header.getX() + size::paneHeaderPadL + size::headerDot + size::rowGap);
        const auto chipsW = fxChipsWidth();
        const auto labelRoom = juce::jmin ((float) (presetButton.getX() - fxHeaderGap) - labelLeft - chipsW, (float) fxLabelMaxW);
        const auto labelW = juce::jmin (textWidth (font (type::paneHeader), paint::caps (type::paneHeader, headerLabel())), labelRoom);
        auto x = labelLeft + labelW + (float) fxChipGap;

        for (const auto& c : shownChips)
        {
            const auto chipW = kit::chipWidth (c.text);
            const auto chip = juce::Rectangle<float> (x, (float) header.getCentreY() - (float) fxChipH / 2.0f, chipW, (float) fxChipH);
            kit::paintChip (g, chip, c.text, c.style);
            chipAreas.push_back (chip.getSmallestIntegerContainer());
            x += std::ceil (chipW) + (float) fxChipGap;
        }
    }
}

} // namespace encore

namespace encore
{

juce::String BlockPanel::getTooltip()
{
    if (fx == nullptr)
        return {};

    const auto mouse = getMouseXYRelative();

    for (size_t i = 0; i < chipAreas.size() && i < shownChips.size(); ++i)
        if (chipAreas[i].contains (mouse))
            return shownChips[i].tooltip;

    // The label: from the dot to the Preset button.
    const auto header = getHeaderBounds();

    if (block.getFileSlot() != nullptr && header.withRight (presetButton.getX()).contains (mouse))
        return block.getLoadedFileInfo();

    return {};
}

} // namespace encore
