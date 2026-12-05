// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/Inspector.h"

#include "engine/blocks/PedalEqBlock.h"
#include "engine/blocks/PluginBlock.h"
#include "model/MidiMapping.h"
#include "session/PatchBuilder.h"
#include "ui/ChainStrip.h"
#include "ui/FxPresets.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreLookAndFeel.h"
#include "ui/theme/Paint.h"

namespace encore
{

using namespace theme;

namespace
{
    bool isOnOff (const Parameter& p)
    {
        const auto& r = p.getSpec().range;
        return juce::approximatelyEqual (r.start, 0.0f) && juce::approximatelyEqual (r.end, 1.0f)
            && juce::approximatelyEqual (r.interval, 1.0f);
    }

    /** Values and choice names as displays show them: a real minus sign
        wherever "-" stands before a digit ("-6.0 dB", "Pad -6 dB"). */
    juce::String display (const juce::String& text)
    {
        static const juce::String minus (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
        juce::String out;

        for (int i = 0; i < text.length(); ++i)
        {
            if (text[i] == '-' && i + 1 < text.length() && (juce::CharacterFunctions::isDigit (text[i + 1]) || text[i + 1] == '.')
                && (i == 0 || ! juce::CharacterFunctions::isLetterOrDigit (text[i - 1])))
                out << minus;
            else
                out << juce::String::charToString (text[i]);
        }

        return out;
    }

    /** An FX Unit's BlockType (plain name and model), or null. */
    const BlockType* fxTypeOf (const Block& block)
    {
        for (const auto& t : getBlockTypes())
            if (t.id == block.getTypeId() && t.newModule && t.model.isNotEmpty())
                return &t;

        return nullptr;
    }

    /** An FX Unit's value: sign and one decimal for a range across zero
        ("+6.0 dB", "0.0 dB", "−1.0 dB"), else the parameter's own text. */
    juce::String fxValueText (const Parameter& p, float v)
    {
        const auto& spec = p.getSpec();

        if (spec.range.start < 0.0f && spec.range.end > 0.0f)
        {
            const auto rounded = std::round (v * 10.0f) / 10.0f;
            const auto sign = rounded > 0.0f ? juce::String ("+") : rounded < 0.0f ? juce::String ("-") : juce::String();
            return display (sign + juce::String (std::abs (rounded), 1) + (spec.unit.isNotEmpty() ? " " + spec.unit : juce::String()));
        }

        return display (p.toText (v));
    }

    /** FX Unit choices shown straight under Character, in this order
        (fx-g7-README §10.3: Capture level and Real pedal clipping go with the
        capture; Supply with the clipping, Adrian 5 Dec); the other setup
        choices follow (Quality). */
    const juce::StringArray& captureChoiceIds()
    {
        static const juce::StringArray ids { "captureLevel", "realClip", "supply" };
        return ids;
    }

    /** Tooltips for FX Unit rows (fx-g7-README §7). */
    juce::String fxTooltip (const juce::String& id)
    {
        if (id == "captureLevel")
            return juce::String (juce::CharPointer_UTF8 ("As captured: the capture's own level. Level-matched: as loud out as in "
                                                          "(measured with noise at \xe2\x88\x92" "18 dBFS when it loads)"));
        if (id == "realClip")
            return "On: the 9 V clip is always in the path, so a hot input clips like a real pedal. "
                   "Off: only when a slider is above 0 dB or Input is Boost";
        if (id == "supply")
            return juce::String (juce::CharPointer_UTF8 ("Where the 9 V clip bites: 18 V clean, 9 V as the pedal, 9 V dying battery "
                                                          "breaks up 6 dB sooner, Starved 12 dB sooner. Only where the clip is in the path "
                                                          "(Boost, a slider up, or Real pedal clipping On). Saved in presets"));
        if (id == "supplyUnheard")
            return "Supply has no effect now: the clip is in the path only with Input on Boost, a slider above 0 dB, "
                   "or Real pedal clipping On";
        if (id == "quality")
            return juce::String (juce::CharPointer_UTF8 ("Oversampling of the 9 V clip: Live 2\xc3\x97, High 4\xc3\x97, Max 8\xc3\x97"));
        return {};
    }

    juce::String signedDisplay (const Parameter& p, float v)
    {
        // "+12 dB" for a toe above zero, as the board writes ranges.
        auto text = display (p.toText (v));
        return v > 0.0f && p.getSpec().range.start < 0.0f ? "+" + text : text;
    }

    const juce::String& middot()
    {
        static const juce::String text (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        return text;
    }

    juce::String typeName (const Block& block)
    {
        if (block.getTypeId() == PluginBlock::typeId)
            return "Plugin";

        for (auto& t : getBlockTypes())
            if (t.id == block.getTypeId())
                return t.displayName;

        return block.getName();
    }
}

//==============================================================================
class Inspector::Content final : public juce::Component,
                                 public juce::TooltipClient
{
public:
    /** The chips' tooltips (fx-g7-README §7): "On expression pedal 2", HOT's. */
    juce::String getTooltip() override
    {
        const auto mouse = getMouseXYRelative();

        for (size_t i = 0; i < params.size() && i < rowBounds.size(); ++i)
        {
            const auto r = rowBounds[i].reduced (size::listPad, 0);

            if (params[i].chip.isNotEmpty() && r.withTrimmedLeft (r.getWidth() - paramChipW()).contains (mouse))
                return params[i].hot ? juce::String ("The pedal is clipping: more than 1 dB of gain reduction")
                                     : "On expression pedal " + juce::String (params[i].pedal);
        }

        return {};
    }

    explicit Content (Inspector& o) : owner (o)
    {
        setVariant (modelField, Variant::field);
        modelField.setFont (font (type::bodySmall));
        modelField.setMinimumHorizontalScale (1.0f);
        addChildComponent (modelField);

        setVariant (stompBox, Variant::field);
        stompBox.setTitle ("Stomp switch");
        stompBox.addItem ("None", 1);

        for (int n = 1; n <= maxStomps; ++n)
            stompBox.addItem ("Stomp " + juce::String (n), n + 1);

        stompBox.onChange = [this]
        {
            if (updating || owner.blockIndex < 0)
                return;

            shownStomp = stompBox.getSelectedId() - 1;
            owner.session.setBlockStomp (owner.blockIndex, shownStomp);

            if (owner.onEdited != nullptr)
                owner.onEdited();
        };
        addChildComponent (stompBox);

        // Plugin blocks: its window, and a way back after the crash guard switched it off.
        for (auto* b : { &openWindowButton, &pluginActionButton })
        {
            setVariant (*b, Variant::small);
            b->setWantsKeyboardFocus (false);
            addChildComponent (b);
        }

        setVariant (pluginActionButton, Variant::primary);   // Turn back on: the fix (18 px: small text)
        openWindowButton.setButtonText (juce::String (juce::CharPointer_UTF8 ("Open plugin window\xe2\x80\xa6")));
        setButtonIcon (openWindowButton, Icon::window, (float) size::smallButtonIcon, false);
        openWindowButton.onClick = [this]
        {
            if (owner.onOpenPluginWindow != nullptr)
                owner.onOpenPluginWindow();
        };

        // FX Units: Preset (the header's menu), Load capture…, Remove. Their
        // fields are popup buttons (fx-g7-on: raised, radius 5), as Settings'.
        setVariant (presetBox, Variant::popup);
        presetBox.setTitle ("Preset");
        presetBox.onOpen = [this]
        {
            if (block != nullptr && owner.presetLibrary != nullptr && owner.blockIndex >= 0)
            {
                juce::Component::SafePointer<Content> safe (this);
                fxPresets::showMenu (presetBox, { owner.session, owner.blockIndex, *owner.presetLibrary,
                                                  [safe]() -> Block* { return safe != nullptr ? safe->block : nullptr; },
                                                  [safe]
                                                  {
                                                      if (safe != nullptr)
                                                      {
                                                          safe->refresh();

                                                          if (safe->owner.onEdited != nullptr)
                                                              safe->owner.onEdited();
                                                      }
                                                  } });
            }
            else
            {
                presetBox.hidePopup();   // no library (tests): nothing to open
            }
        };
        addChildComponent (presetBox);

        addChildComponent (characterField);

        for (auto* b : { &loadButton, &removeButton })
        {
            setVariant (*b, Variant::small);
            addChildComponent (b);
        }

        loadButton.setButtonText (juce::String (juce::CharPointer_UTF8 ("Load capture\xe2\x80\xa6")));
        loadButton.setTooltip ("Put a NAM capture of a real pedal's buffer/op-amp stage in front of the bands");
        loadButton.onClick = [this] { if (owner.onLoadFile != nullptr) owner.onLoadFile(); };
        setButtonIcon (removeButton, Icon::close, 8.0f, false);   // the board's 8 px ×
        removeButton.setTitle ("Remove");
        removeButton.setTooltip ("Remove: back to DSP only");
        removeButton.onClick = [this]
        {
            // Removing may rebuild the patch (and this inspector): after the click.
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Content> (this), index = owner.blockIndex]
            {
                if (safe != nullptr && safe->owner.session.removeBlockFile (index) && safe->owner.onEdited != nullptr)
                    safe->owner.onEdited();
            });
        };

        pluginActionButton.onClick = [this]
        {
            // Turning it back on may rebuild the patch (and this inspector): after the click.
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Content> (this), index = owner.blockIndex]
            {
                if (safe != nullptr)
                    safe->owner.session.turnPluginBackOn (index);
            });
        };
    }

    /** Read-only rows after Type (the merge: Paths, Output, Latency). */
    struct TextRow
    {
        juce::String key;
        juce::StringArray lines;   // one row per line
        juce::String tail;         // muted, after the last line
        bool operator== (const TextRow&) const = default;
    };

    void setTextRows (const std::vector<TextRow>& rows)
    {
        if (rows == textRows)
            return;

        textRows = rows;
        layOut();
    }

    void setBlock (Block* newBlock)
    {
        block = newBlock;
        textRows.clear();
        plugin = dynamic_cast<PluginBlock*> (block);
        switches.clear();
        values.clear();
        params.clear();
        onOff.clear();
        hiddenParams = 0;
        pluginStatus.clear();
        pluginAction.clear();
        fxType = block != nullptr ? fxTypeOf (*block) : nullptr;
        pedalEq = dynamic_cast<PedalEqBlock*> (block);
        choiceBoxes.clear();
        choiceParams.clear();
        shownPreset = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94"));   // not yet shown
        character.clear();

        if (block != nullptr)
        {
            // An FX Unit's choices are fields (Q, Input; then Capture level,
            // Real pedal clipping, Quality: §7), never tick boxes.
            if (fxType != nullptr)
            {
                std::vector<Parameter*> face, withCapture, setup;

                for (auto& p : block->getParameters())
                    if (p->isChoice())
                        (captureChoiceIds().contains (p->getSpec().id) ? withCapture
                            : block->isPresetParameter (*p) ? face : setup).push_back (p.get());

                std::sort (withCapture.begin(), withCapture.end(), [] (auto* a, auto* b)
                           { return captureChoiceIds().indexOf (a->getSpec().id) < captureChoiceIds().indexOf (b->getSpec().id); });
                faceChoices = (int) face.size();
                withCaptureChoices = (int) withCapture.size();

                for (auto* list : { &face, &withCapture, &setup })
                    for (auto* param : *list)
                    {
                        choiceParams.push_back (param);
                        auto* box = choiceBoxes.add (new juce::ComboBox());
                        setVariant (*box, Variant::popup);
                        box->setTitle (param->getSpec().name);
                        box->setTooltip (fxTooltip (param->getSpec().id));

                        for (int i = 0; i < param->getNumChoices(); ++i)
                            box->addItem (display (param->getSpec().choices[i]), i + 1);

                        box->onChange = [this, box, param]
                        {
                            if (updating)
                                return;

                            param->setValue ((float) (box->getSelectedId() - 1));

                            if (owner.onEdited != nullptr)
                                owner.onEdited();
                        };
                        addAndMakeVisible (box);
                    }
            }

            for (auto& p : block->getParameters())
            {
                if (plugin != nullptr && (int) params.size() >= size::inspectorPluginParams)
                {
                    ++hiddenParams;
                    continue;
                }

                if (fxType != nullptr && p->isChoice())
                    continue;   // a field above

                if (fxType == nullptr && isOnOff (*p))
                {
                    onOff.push_back (p.get());
                    auto* b = switches.add (new juce::ToggleButton ("On"));
                    b->setTitle (p->getSpec().name);
                    b->setWantsKeyboardFocus (false);
                    b->setToggleState (p->getValue() >= 0.5f, juce::dontSendNotification);
                    b->onClick = [this, b, param = p.get()]
                    {
                        param->setValue (b->getToggleState() ? 1.0f : 0.0f);

                        if (owner.onEdited != nullptr)
                            owner.onEdited();
                    };
                    addAndMakeVisible (b);
                }
                else
                {
                    auto* param = p.get();
                    params.push_back ({ param, {}, -1, false, -1.0f });
                    auto* l = values.add (new juce::Label());
                    l->setFont (font (type::body));
                    l->setJustificationType (juce::Justification::centredRight);
                    l->setColour (juce::Label::textColourId, paint::c (colour::textRow));
                    l->setBorderSize ({});

                    // Typed values are in the parameter's units; a plugin's are its own text.
                    if (plugin == nullptr)
                    {
                        l->setEditable (false, true, false);   // double-click to type an exact value
                        l->setTooltip ("Double-click to type a value");
                    }

                    l->setTitle (param->getSpec().name);
                    l->onTextChange = [this, l, param]
                    {
                        const auto typed = l->getText().replace (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")), "-")
                                                       .retainCharacters ("-+.0123456789").getFloatValue();
                        param->setValue (param->getSpec().range.snapToLegalValue (typed));

                        if (owner.onEdited != nullptr)
                            owner.onEdited();

                        refresh (true);
                    };
                    addAndMakeVisible (l);
                }
            }
        }

        setVariant (stompBox, fxType != nullptr ? Variant::popup : Variant::field);
        modelField.setVisible (fxType == nullptr && block != nullptr && block->getFileSlot() != nullptr);
        const auto fxCapture = fxType != nullptr && block->getFileSlot() != nullptr;
        presetBox.setVisible (fxType != nullptr);
        characterField.setVisible (fxCapture);
        loadButton.setVisible (fxCapture);
        stompBox.setVisible (block != nullptr);
        openWindowButton.setVisible (plugin != nullptr);
        refresh (true);
    }

    /** Re-reads everything; repaints and re-lays out only when something changed. */
    void refresh (bool force = false)
    {
        auto relayout = force;
        auto changed = force;

        // Block section.
        auto newModel = juce::String(), newModelTip = juce::String(), newFormat = juce::String();

        if (block != nullptr && block->getFileSlot() != nullptr)
        {
            const auto file = block->getLoadedFile();
            newModel = file == juce::File() ? juce::String ("(none)") : file.getFileNameWithoutExtension();
            newModelTip = file.getFullPathName();
            newFormat = display (block->getLoadedFileInfo());
        }

        if (fxType != nullptr)
        {
            // Preset: "Mid push", "Mid push (edited)", "—".
            const auto preset = owner.blockIndex >= 0 ? fxPresets::buttonText (owner.session, owner.blockIndex, *block)
                                                            .fromFirstOccurrenceOf ("Preset: ", false, false)
                                                      : juce::String();

            if (preset != shownPreset)
            {
                shownPreset = preset;
                presetBox.setText (preset, juce::dontSendNotification);
                presetBox.setTooltip (preset);
            }

            {
                const juce::ScopedValueSetter<bool> guard (updating, true);

                for (size_t i = 0; i < choiceParams.size() && (int) i < choiceBoxes.size(); ++i)
                    if (const auto id = choiceParams[i]->getChoiceIndex() + 1; choiceBoxes[(int) i]->getSelectedId() != id)
                        choiceBoxes[(int) i]->setSelectedId (id, juce::dontSendNotification);
            }

            if (block->getFileSlot() != nullptr)
            {
                // Character: DSP only (muted), the capture (text), or not on this computer (amber).
                const auto text = display (block->getLoadedFileInfo());
                const auto requested = block->getRequestedFile().isNotEmpty();
                const auto loaded = block->getLoadedFile() != juce::File();
                const auto tone = loaded ? colour::textRow : requested ? colour::chipAmberText : colour::textTertiary;   // #FFD27A, as NOT HERE

                if (text != character || tone != characterTone)
                {
                    character = text;
                    characterTone = tone;
                    characterField.set (text, tone);
                }

                // Remove while there is a capture, here or only named by the show;
                // Capture level only with one playing.
                if (removeButton.isVisible() != (requested || loaded))
                {
                    removeButton.setVisible (requested || loaded);
                    relayout = true;
                }

                for (int i = faceChoices; i < faceChoices + withCaptureChoices && i < choiceBoxes.size(); ++i)
                    if (choiceParams[(size_t) i]->getSpec().id == "captureLevel" && choiceBoxes[i]->isEnabled() != loaded)
                    {
                        choiceBoxes[i]->setEnabled (loaded);
                        changed = true;
                    }
            }

            // Supply only matters where the clip is in the path (Adrian, 5 Dec, after the U1 audit).
            if (pedalEq != nullptr)
                for (int i = 0; i < choiceBoxes.size(); ++i)
                    if (const auto heard = pedalEq->isClipHeard();
                        choiceParams[(size_t) i]->getSpec().id == "supply" && choiceBoxes[i]->isEnabled() != heard)
                    {
                        choiceBoxes[i]->setEnabled (heard);
                        choiceBoxes[i]->setTooltip (heard ? fxTooltip ("supply") : fxTooltip ("supplyUnheard"));
                        changed = true;
                    }
        }

        if (plugin != nullptr)
        {
            const auto& ref = plugin->getPluginRef();
            newModel = ref.name + (ref.maker.isNotEmpty() ? middot() + ref.maker : juce::String());
            pluginNameOnly = ref.name;
            newFormat = plugin->isLoaded() ? display (plugin->getLoadedFileInfo()) : ref.format;

            const auto fault = plugin->getFault();
            const auto status = ! plugin->isLoaded() ? (plugin->getLoadError().isNotEmpty() ? plugin->getLoadError() : juce::String ("Not loaded"))
                              : fault != PluginBlock::Fault::none ? plugin->getFaultText()
                                                                  : juce::String ("Running");
            const auto action = fault == PluginBlock::Fault::crashed ? juce::String ("Load again")
                              : plugin->canTurnBackOn()               ? juce::String ("Turn back on")
                                                                      : juce::String();
            // Never hasEditor(): for VST3 it makes the plugin build its window
            // and throw it away, which crashes some plugins. Opening falls back
            // to a parameter list if it has none.
            const auto canOpen = plugin->getInstance() != nullptr;

            if (status != pluginStatus || action != pluginAction || canOpen != openWindowButton.isEnabled())
            {
                pluginStatus = status;
                pluginAction = action;
                pluginProblem = ! plugin->isLoaded() || fault != PluginBlock::Fault::none;
                pluginActionButton.setButtonText (action);
                pluginActionButton.setVisible (action.isNotEmpty());
                openWindowButton.setEnabled (canOpen);
                relayout = true;
            }

            if (newModel != pluginName || newFormat != format)
            {
                pluginName = newModel;
                format = newFormat;
                relayout = true;
            }
        }
        else if (fxType == nullptr && (newModel != modelField.getText() || newFormat != format))
        {
            modelField.setText (newModel, juce::dontSendNotification);
            modelField.setTooltip (newModelTip);
            format = newFormat;
            relayout = true;
        }

        if (block != nullptr && owner.blockIndex >= 0)
        {
            // Only when the saved value changed (e.g. from the chain's menu): a
            // choice just made here reaches onChange a moment later (ComboBox
            // notifies asynchronously), and must not be undone before that.
            const juce::ScopedValueSetter<bool> guard (updating, true);
            const auto stomp = owner.session.getBlockStomp (owner.blockIndex);

            if (force || stomp != shownStomp)
            {
                shownStomp = stomp;
                stompBox.setSelectedId (stomp + 1, juce::dontSendNotification);
            }
        }

        for (size_t i = 0; i < onOff.size() && (int) i < switches.size(); ++i)
            if (const auto on = onOff[i]->getValue() >= 0.5f; switches[(int) i]->getToggleState() != on)
                switches[(int) i]->setToggleState (on, juce::dontSendNotification);

        // Parameters: value text, bar, pedal.
        for (size_t i = 0; i < params.size(); ++i)
        {
            auto& p = params[i];
            const auto v = p.parameter->getValue();
            const auto pedal = owner.session.getExpressionPedal (owner.blockIndex, p.parameter->getSpec().id);
            const auto proportion = p.parameter->getSpec().range.convertTo0to1 (juce::jlimit (p.parameter->getSpec().range.start,
                                                                                              p.parameter->getSpec().range.end, v));
            auto* label = values[(int) i];

            // Text only when the value moved (a plugin's text comes from the plugin).
            if (force || ! juce::exactlyEqual (v, p.shownValue))
            {
                p.shownValue = v;

                const auto text = fxType != nullptr ? fxValueText (*p.parameter, v) : display (p.parameter->toText (v));

                if (text != label->getText() && ! label->isBeingEdited())
                    label->setText (text, juce::dontSendNotification);
            }

            // HOT next to Level while the pedal clips (it wins over EXP there).
            const auto hot = pedalEq != nullptr && p.parameter->getSpec().id == "level" && pedalEq->isEnabled() && pedalEq->isHot();

            if (pedal != p.pedal || hot != p.hot || std::abs (proportion - p.proportion) > 0.002f)
            {
                p.pedal = pedal;
                p.hot = hot;
                p.proportion = proportion;
                p.chip = hot ? juce::String ("HOT") : pedal > 0 ? "EXP " + juce::String (pedal) : juce::String();
                if (i < rowBounds.size())
                    repaint (rowBounds[i]);
            }
        }

        // Assignments of the patch: stomp switches and pedals.
        juce::StringArray newAssignments, others;   // this block's first, then the rest of the patch's

        if (owner.chain != nullptr)
        {
            const auto& blocks = owner.chain->getBlocks();

            for (int b = 0; b < (int) blocks.size(); ++b)
                if (const auto stomp = owner.session.getBlockStomp (b); stomp > 0)
                    (b == owner.blockIndex ? newAssignments : others).add ("Stomp " + juce::String (stomp) + "\t"
                                        + (blocks[(size_t) b]->getTypeId() == juce::String (splitBlockType) ? juce::String ("Split: path B on/off")
                                                                                                             : blocks[(size_t) b]->getName() + " on/off"));

            for (int b = 0; b < (int) blocks.size(); ++b)
                for (auto& p : blocks[(size_t) b]->getParameters())
                    if (const auto a = owner.session.getExpressionAssignment (b, p->getSpec().id); a.has_value() && a->pedal > 0)
                    {
                        // Heel and toe as the patch sets them (the engine's range, not the parameter's).
                        const auto name = b == owner.blockIndex ? p->getSpec().name : blocks[(size_t) b]->getName() + " " + p->getSpec().name;
                        (b == owner.blockIndex ? newAssignments : others).add ("EXP " + juce::String (a->pedal) + "\t" + name + middot()
                                            + "heel " + signedDisplay (*p, a->min) + ", toe " + signedDisplay (*p, a->max));
                    }
        }

        newAssignments.addArray (others);

        if (newAssignments != assignments)
        {
            assignments = newAssignments;
            relayout = true;
        }

        if (relayout)
            layOut();
        else if (changed)
            repaint();
    }

    /** Lays out for the current width and sets the height it needs. */
    void layOut()
    {
        const auto w = getWidth();
        auto y = 0;

        // BLOCK
        // The boards' section heads are 25 px (BLOCK), and 1 px line + 25 below
        // it (PARAMETERS, ASSIGNMENTS): Type at 110 and PARAMETERS' first row at
        // 415 in 1440 x 900 (v32-edit, fx-g7-on).
        blockHeader = { 0, y, w, sectionHeadH };
        y += sectionHeadH + size::inspectorPadTop;

        const auto valueX = size::inspectorPadX + keyWidth() + size::inspectorColGap;
        const auto valueW = juce::jmax (0, w - valueX - size::inspectorPadX);
        // Plugin blocks space their rows a pixel wider, as on the board.
        const auto gap = plugin != nullptr ? size::inspectorPluginRowGap : size::inspectorRowGap;
        const auto row = [&] (int h) { const auto r = juce::Rectangle<int> (valueX, y, valueW, h); y += h + gap; return r; };
        keys.clear();

        if (block != nullptr && fxType != nullptr)
        {
            // FX Unit (fx-g7-on): the type line, Preset, the face's choices,
            // Character with its buttons, the capture's and setup choices.
            typeText = "FX Unit" + middot() + fxType->displayName + middot() + fxType->model;
            typeBounds = { size::inspectorPadX, y, w - 2 * size::inspectorPadX, fxTypeRowH };
            y += fxTypeRowH + gap;

            keys.push_back ({ "Preset", row (size::fieldHeight) });
            presetBox.setBounds (keys.back().second);

            const auto choiceRow = [&] (int i)
            {
                keys.push_back ({ choiceParams[(size_t) i]->getSpec().name, row (size::fieldHeight) });
                choiceBoxes[i]->setBounds (keys.back().second);
            };

            for (int i = 0; i < faceChoices && i < choiceBoxes.size(); ++i)
                choiceRow (i);

            if (block->getFileSlot() != nullptr)
            {
                keys.push_back ({ "Character", row (size::fieldHeight) });
                characterField.setBounds (keys.back().second);
                y += fxButtonGap - gap;   // Load capture… sits 4 px under the field

                const auto buttons = row (size::buttonSmallHeight);
                const auto loadW = loadButton.getBestWidthForHeight (size::buttonSmallHeight);
                loadButton.setBounds (buttons.withWidth (loadW).withHeight (size::buttonSmallHeight + size::buttonDrop));
                removeButton.setBounds (buttons.getX() + loadW + fxButtonGapX, buttons.getY(),
                                        size::buttonSmallHeight, size::buttonSmallHeight + size::buttonDrop);
            }

            for (int i = faceChoices; i < choiceBoxes.size(); ++i)
                choiceRow (i);

            keys.push_back ({ "Stomp switch", row (size::fieldHeight) });
            stompBox.setBounds (keys.back().second);
        }
        else if (block != nullptr)
        {
            typeText = typeName (*block);
            keys.push_back ({ "Type", row (size::inspectorTextH) });

            for (const auto& t : textRows)
                keys.push_back ({ t.key, row (size::inspectorTextH * juce::jmax (1, t.lines.size())) });

            if (plugin != nullptr)
            {
                // A line up to 4 % too long is squeezed rather than wrapped (font metrics differ a little between renderers).
                const auto lines = [&] (const juce::String& text) { return textWidth (font (type::bodySmall), text) > (float) valueW * fitSqueeze ? 2 : 1; };
                keys.push_back ({ "Plugin", row (size::inspectorTextH * lines (pluginName)) });
                keys.push_back ({ "Format", row (size::inspectorTextH * lines (format)) });
                keys.push_back ({ "Status", row (size::inspectorTextH * lines (pluginStatus)) });

                if (pluginActionButton.isVisible())
                    pluginActionButton.setBounds (row (size::buttonSmallHeight).withWidth (pluginActionButton.getBestWidthForHeight (size::buttonSmallHeight)));

                openWindowButton.setBounds (row (size::buttonSmallHeight).withWidth (openWindowButton.getBestWidthForHeight (size::buttonSmallHeight)));
            }
            else if (block->getFileSlot() != nullptr)
            {
                keys.push_back ({ "Model", row (size::fieldHeight) });
                modelField.setBounds (keys.back().second);

                const auto twoLines = textWidth (font (type::bodySmall), format) > (float) valueW;
                keys.push_back ({ "Format", row (twoLines ? size::inspectorTextH * 2 : size::inspectorTextH) });
            }

            keys.push_back ({ "Stomp switch", row (size::fieldHeight) });
            stompBox.setBounds (plugin != nullptr ? keys.back().second.withWidth (juce::jmin (valueW, size::inspectorPluginStompW))
                                                  : keys.back().second);

            for (int i = 0; i < switches.size() && i < (int) onOff.size(); ++i)
            {
                keys.push_back ({ onOff[(size_t) i]->getSpec().name, row (size::inspectorTextH + 1) });
                switches[i]->setBounds (keys.back().second);
            }
        }

        y += size::inspectorPadBottom - gap;

        // PARAMETERS
        paramsHeader = { 0, y, w, 1 + sectionHeadH };
        y += 1 + sectionHeadH + size::listPad;
        rowBounds.clear();

        for (size_t i = 0; i < params.size(); ++i)
        {
            rowBounds.push_back ({ size::inspectorListPadX, y, w - 2 * size::inspectorListPadX, size::rowHeight });
            const auto r = rowBounds.back().reduced (size::listPad, 0);
            values[(int) i]->setBounds (r.withX (r.getRight() - paramChipW() - size::inspectorRowGap - paramValueW()).withWidth (paramValueW()));
            y += size::rowHeight;
        }

        if (hiddenParams > 0)
        {
            moreParams = { size::inspectorListPadX + size::listPad, y, w - 2 * (size::inspectorListPadX + size::listPad), size::rowHeight };
            y += size::rowHeight;
        }

        y += size::inspectorPadBottom - size::listPad;

        // ASSIGNMENTS
        assignHeader = { 0, y, w, 1 + sectionHeadH };
        y += 1 + sectionHeadH + size::listPad;
        assignBounds.clear();

        for (auto& a : assignments)
        {
            const auto textW = w - 2 * size::inspectorListPadX - 2 * size::rowPadX - size::assignKeyW - 2 * size::rowGap - size::assignArrowW;
            const auto lines = textWidth (font (type::body), a.fromFirstOccurrenceOf ("\t", false, false)) > (float) textW ? 2 : 1;
            const auto h = lines == 1 ? size::rowHeight : size::rowHeight + size::inspectorTextH;
            assignBounds.push_back ({ size::inspectorListPadX, y, w - 2 * size::inspectorListPadX, h });
            y += h;
        }

        y += size::inspectorPadBottom;
        setSize (w, y);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        kit::paintSubheader (g, blockHeader, "BLOCK", {}, false);   // the first: no line above

        if (fxType != nullptr)
            paint::text (g, typeText, typeBounds.toFloat(), type::label, colour::textTertiary);

        // Capture level's label greys with its field (DSP only).
        const auto greyed = [this] (const juce::String& key)
        {
            for (int i = 0; i < choiceBoxes.size(); ++i)
                if (choiceParams[(size_t) i]->getSpec().name == key)
                    return ! choiceBoxes[i]->isEnabled();

            return false;
        };

        for (auto& [key, r] : keys)
        {
            const auto keyArea = juce::Rectangle<int> (size::inspectorPadX, r.getY(), keyWidth(), juce::jmin (r.getHeight(), size::fieldHeight));
            paint::text (g, key, keyArea.toFloat(), type::label, fxType != nullptr && greyed (key) ? colour::textDisabled : colour::textTertiary);

            if (key == "Type")
                paint::text (g, typeText, r.toFloat(), type::bodySmall, colour::text);
            else if (const auto* t = findTextRow (key))
            {
                // Each line in its own row; the tail muted after the last.
                for (int i = 0; i < t->lines.size(); ++i)
                {
                    auto line = r.toFloat().withY ((float) (r.getY() + i * size::inspectorTextH)).withHeight ((float) size::inspectorTextH);
                    const auto w = textWidth (font (type::bodySmall), t->lines[i]);
                    paint::text (g, t->lines[i], line.removeFromLeft (w + 1.0f), type::bodySmall, colour::text);

                    if (i == t->lines.size() - 1 && t->tail.isNotEmpty())
                        paint::text (g, " " + t->tail, line, type::bodySmall, colour::textMuted);
                }
            }
            else if (key == "Plugin" && textWidth (font (type::bodySmall), pluginName) <= (float) r.getWidth())
            {
                // The name, then " · maker" muted.
                auto line = r.toFloat();
                const auto nameW = textWidth (font (type::bodySmall), pluginNameOnly);
                paint::text (g, pluginNameOnly, line.removeFromLeft (nameW), type::bodySmall, colour::text);
                paint::text (g, pluginName.substring (pluginNameOnly.length()), line, type::bodySmall, colour::textMuted);
            }
            else if (key == "Format" || key == "Plugin" || key == "Status")
            {
                const auto& text = key == "Format" ? format : key == "Plugin" ? pluginName : pluginStatus;
                g.setFont (font (type::bodySmall));
                g.setColour (paint::c (key == "Plugin" ? colour::text
                                       : key == "Status" ? (pluginProblem ? colour::amber : colour::statusRunning)
                                                         : colour::textSoft));
                const auto oneLine = r.getHeight() < 2 * size::inspectorTextH;
                g.drawFittedText (text, r, juce::Justification::centredLeft, oneLine ? 1 : 2, oneLine ? 1.0f / fitSqueeze : 1.0f);
            }
        }

        kit::paintSubheader (g, paramsHeader, "PARAMETERS", juce::String (juce::CharPointer_UTF8 ("value \xc2\xb7 pedal")));

        for (size_t i = 0; i < params.size() && i < rowBounds.size(); ++i)
        {
            auto r = rowBounds[i].reduced (size::listPad, 0).toFloat();
            const auto& p = params[i];
            paint::text (g, p.parameter->getSpec().name, r.removeFromLeft ((float) paramNameW()), type::body, colour::textSoft);
            r.removeFromLeft ((float) size::inspectorRowGap);

            const auto chip = r.removeFromRight ((float) paramChipW());
            r.removeFromRight ((float) size::inspectorRowGap + (float) paramValueW() + (float) size::inspectorRowGap);
            const auto bar = r.withSizeKeepingCentre (r.getWidth(), (float) size::inspectorBarH);
            const auto& range = p.parameter->getSpec().range;

            if (fxType != nullptr && range.start < 0.0f && range.end > 0.0f)
            {
                // From zero (fx-g7-on): the track, a 1 x 8 zero mark, the bar to the value.
                const auto zeroX = bar.getX() + bar.getWidth() * range.convertTo0to1 (0.0f);
                const auto valueX = bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, p.proportion);
                g.setColour (paint::c (fx::colour::paramBarTrack));
                g.fillRoundedRectangle (bar, (float) size::inspectorBarH * 0.5f);
                g.setColour (paint::c (fx::colour::paramBarZero));
                g.fillRect (juce::Rectangle<float> (std::floor (zeroX), bar.getCentreY() - 4.0f, 1.0f, 8.0f));

                if (std::abs (valueX - zeroX) > 0.01f)
                {
                    g.setColour (paint::c (p.pedal > 0 ? fx::colour::expBlue : fx::colour::paramBar));
                    g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (zeroX, valueX), bar.getY(), std::abs (valueX - zeroX), bar.getHeight()),
                                            (float) size::inspectorBarH * 0.5f);
                }
            }
            else
            {
                // The bar: #8E8E95, or blue when a pedal moves it.
                g.setColour (paint::c (colour::meterTrack));
                g.fillRoundedRectangle (bar, (float) size::inspectorBarH * 0.5f);
                g.setColour (paint::c (p.pedal > 0 ? colour::pedalBar : colour::textTertiary));
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, p.proportion)), (float) size::inspectorBarH * 0.5f);
            }

            if (p.chip.isNotEmpty())
            {
                const auto c = chip.withSizeKeepingCentre (chip.getWidth(), (float) size::chipH);
                g.setColour (paint::c (p.hot ? colour::chipAmberBg : colour::expChipFill));
                g.fillRoundedRectangle (c, (float) size::chipRadius);
                paint::text (g, p.chip, c, type::chip, p.hot ? colour::chipAmberText : colour::expChipText, juce::Justification::centred);
            }
        }

        if (hiddenParams > 0)
            paint::text (g, "+ " + juce::String (hiddenParams) + " more in the plugin window", moreParams.toFloat(), type::body, colour::textMuted);

        kit::paintSubheader (g, assignHeader, "ASSIGNMENTS", "right-click a knob or block");

        for (size_t i = 0; i < (size_t) assignments.size() && i < assignBounds.size(); ++i)
        {
            auto r = assignBounds[i].reduced (size::rowPadX, 0).toFloat();
            const auto key = assignments[(int) i].upToFirstOccurrenceOf ("\t", false, false);
            const auto text = assignments[(int) i].fromFirstOccurrenceOf ("\t", false, false);

            if (key.isEmpty())
            {
                paint::text (g, text, r, type::body, colour::textMuted);
                continue;
            }

            paint::text (g, key, r.removeFromLeft ((float) size::assignKeyW), type::body, colour::textSoft);
            r.removeFromLeft ((float) size::rowGap);
            paint::text (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92")), r.removeFromLeft ((float) size::assignArrowW),
                         type::body, colour::textDim);
            r.removeFromLeft ((float) size::rowGap);
            g.setFont (font (type::body));
            g.setColour (paint::c (colour::textRow));
            g.drawFittedText (text, r.toNearestInt(), juce::Justification::centredLeft, 2, 1.0f);
        }
    }

private:
    struct ParamRow
    {
        Parameter* parameter = nullptr;
        juce::String chip;
        int pedal = -1;
        bool hot = false;
        float proportion = -1.0f;
        float shownValue = -1.0f;
    };

    Inspector& owner;
    Block* block = nullptr;
    PluginBlock* plugin = nullptr;
    juce::TextButton openWindowButton, pluginActionButton;
    juce::String pluginName, pluginStatus, pluginAction;
    bool pluginProblem = false;
    juce::String pluginNameOnly;
    static constexpr float fitSqueeze = 1.04f;
    static constexpr int sectionHeadH = size::paneHeader + 1;   // BLOCK, PARAMETERS, ASSIGNMENTS (under their line)

    /** Plugin blocks: a wider key column ("Stomp switch" on one line), as on the board. */
    int keyWidth() const noexcept
    {
        return fxType != nullptr ? fx::size::inspectorLabelW : plugin != nullptr ? size::inspectorPluginKeyW : size::inspectorKeyW;
    }

    // FX Units' PARAMETERS columns (fx-g7-on: name 50, bar 82, value 60, chip 40 in 250).
    int paramNameW() const noexcept  { return fxType != nullptr ? 50 : size::inspectorNameW; }
    int paramValueW() const noexcept { return fxType != nullptr ? 60 : size::meterValueW; }
    int paramChipW() const noexcept  { return fxType != nullptr ? 40 : size::inspectorChipW; }

    static constexpr int fxTypeRowH = 18;     // "FX Unit · Pedal EQ · G7" (11.5 px on an 18 px line)
    static constexpr int fxButtonGap = 4;     // Character's field to Load capture…
    static constexpr int fxButtonGapX = 6;    // Load capture… to Remove
    static constexpr int characterInset = 9;  // the text inside the Character field

    const TextRow* findTextRow (const juce::String& key) const noexcept
    {
        for (const auto& t : textRows)
            if (t.key == key)
                return &t;

        return nullptr;
    }

    std::vector<TextRow> textRows;
    int hiddenParams = 0;
    juce::Rectangle<int> moreParams;
    bool updating = false;
    int shownStomp = -1;

    juce::Label modelField;
    juce::ComboBox stompBox;

    /** The Preset field: a field like the others whose popup is the preset menu. */
    struct PresetBox final : public juce::ComboBox
    {
        std::function<void()> onOpen;
        void showPopup() override { if (onOpen != nullptr) onOpen(); }
    };

    // FX Units
    const BlockType* fxType = nullptr;
    PedalEqBlock* pedalEq = nullptr;
    PresetBox presetBox;
    /** Character: a read-only field, its text on one line at full size with
        "…" (fx-g7-long-names), all of it in the tooltip. */
    struct CharacterField final : public juce::Component,
                                  public juce::SettableTooltipClient
    {
        juce::String text;
        juce::uint32 tone = 0;

        void set (const juce::String& t, juce::uint32 c)
        {
            text = t;
            tone = c;
            setTooltip (t);
            setTitle ("Character");
            setDescription (t);
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            paint::inset (g, getLocalBounds().toFloat(), colour::fieldFill, colour::fieldBorder, (float) size::fieldRadius, colour::fieldShadow);
            g.setFont (font (type::bodySmall));
            g.setColour (paint::c (tone));
            g.drawText (text, getLocalBounds().reduced (characterInset, 0), juce::Justification::centredLeft, true);
        }
    };

    CharacterField characterField;
    juce::TextButton loadButton, removeButton;
    juce::OwnedArray<juce::ComboBox> choiceBoxes;
    std::vector<Parameter*> choiceParams;
    int faceChoices = 0, withCaptureChoices = 0;
    juce::String shownPreset, character;
    juce::uint32 characterTone = 0;
    juce::Rectangle<int> typeBounds;
    juce::OwnedArray<juce::ToggleButton> switches;
    std::vector<Parameter*> onOff;
    juce::OwnedArray<juce::Label> values;
    std::vector<ParamRow> params;

    juce::String typeText, format;
    juce::StringArray assignments;
    juce::Rectangle<int> blockHeader, paramsHeader, assignHeader;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> keys;
    std::vector<juce::Rectangle<int>> rowBounds, assignBounds;
};

//==============================================================================
Inspector::Inspector (ShowSession& s) : session (s), content (std::make_unique<Content> (*this))
{
    setHeader ("Inspector");
    setTitle ("Inspector");
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (size::scrollbar);
    viewport.setViewedComponent (content.get(), false);
    addAndMakeVisible (viewport);
    info.onButton = [this] (int section) { if (onInfoButton != nullptr) onInfoButton (section); };
}

void Inspector::setInfo (const juce::String& kind, const juce::String& right, const std::vector<kit::InfoList::Section>& sections)
{
    if (! showingInfo)
    {
        showingInfo = true;
        chain = nullptr;
        blockIndex = -1;
        content->setBlock (nullptr);
        viewport.setViewedComponent (&info, false);
    }

    setHeader ("Inspector" + middot() + kind, right);
    info.setSections (sections);
    resized();
}

Inspector::~Inspector() = default;

void Inspector::setPresetLibrary (PresetLibrary* library)
{
    presetLibrary = library;
}

void Inspector::setBlock (Chain* newChain, int index)
{
    if (showingInfo)
    {
        showingInfo = false;
        viewport.setViewedComponent (content.get(), false);
    }

    chain = newChain;
    blockIndex = chain != nullptr && juce::isPositiveAndBelow (index, (int) chain->getBlocks().size()) ? index : -1;
    auto* block = blockIndex >= 0 ? chain->getBlocks()[(size_t) blockIndex].get() : nullptr;

    setHeader (block != nullptr ? "Inspector" + middot() + ChainStrip::describe (*block).kindLabel : juce::String ("Inspector"));
    shownCpu.clear();
    content->setBlock (block);
    shownLatency = std::numeric_limits<int>::min();
    refreshMergeRows();
    resized();
}

void Inspector::refreshMergeRows()
{
    // The merge: what each path holds, what comes out, how the paths line up.
    if (chain == nullptr || blockIndex < 0 || ! chain->hasSplit() || blockIndex != chain->getMergeIndex())
        return;

    const auto diff = chain->getPathLatencyDifference();

    if (diff == shownLatency)
        return;

    shownLatency = diff;
    const auto& blocks = chain->getBlocks();
    juce::StringArray a, b;

    for (int i = chain->getSplitIndex() + 1; i < chain->getMergeIndex(); ++i)
        a.add (blocks[(size_t) i]->getName());

    for (int i = chain->getNumMainBlocks(); i < (int) blocks.size(); ++i)
        b.add (blocks[(size_t) i]->getName());

    const auto path = [] (const char* name, const juce::StringArray& names)
    {
        return juce::String (name) + ": " + (names.isEmpty() ? juce::String ("dry") : names.joinIntoString (" + "));
    };

    const auto ms = std::abs (diff) * 1000.0 / juce::jmax (1.0, chain->getSpec().sampleRate);
    Content::TextRow latency { "Latency", {}, {} };

    if (diff == 0)
        latency.lines.add ("Lined up");
    else
    {
        latency.lines.add (juce::String (diff > 0 ? "A" : "B") + " delayed " + juce::String (ms, 1) + " ms");
        latency.tail = chain->isAlignmentLimited() ? "(as far as it can)" : "to line up";
    }

    content->setTextRows ({ { "Paths", juce::StringArray (path ("A", a), path ("B", b)), {} },
                            { "Output", juce::StringArray (chain->getOutputChannels() == 2 ? "Stereo" : "Mono"), {} },
                            latency });
}

void Inspector::refresh()
{
    if (chain != nullptr && blockIndex >= 0)
    {
        const auto& block = *chain->getBlocks()[(size_t) blockIndex];
        const auto cpu = block.isEnabled() ? juce::String (block.getCpuLoad() * 100.0, 1) + "% CPU" : juce::String();

        if (cpu != shownCpu)
        {
            shownCpu = cpu;
            setHeaderRightText (cpu);
        }
    }

    if (! showingInfo)
    {
        refreshMergeRows();   // (latency is known once the patch is prepared)
        content->refresh();
    }
}

void Inspector::resized()
{
    Pane::resized();
    viewport.setBounds (getContentBounds());

    if (showingInfo)
    {
        info.setSize (viewport.getMaximumVisibleWidth(), info.getIdealHeight (viewport.getMaximumVisibleWidth()));
        return;
    }

    content->setSize (viewport.getMaximumVisibleWidth(), content->getHeight());
    content->layOut();
    content->setSize (viewport.getWidth() - (content->getHeight() > viewport.getHeight() ? viewport.getScrollBarThickness() : 0),
                      content->getHeight());
    content->layOut();
}

} // namespace encore
