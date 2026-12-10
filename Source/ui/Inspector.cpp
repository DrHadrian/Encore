// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/Inspector.h"

#include "engine/blocks/PedalEqBlock.h"
#include "engine/blocks/PedalGateBlock.h"
#include "engine/blocks/StudioGateBlock.h"
#include "engine/blocks/PluginBlock.h"
#include "model/MidiMapping.h"
#include "session/PatchBuilder.h"
#include "ui/ChainStrip.h"
#include "ui/FxPresets.h"
#include "ui/PedalGateStage.h"
#include "ui/StudioGateStage.h"
#include "session/BlockNames.h"
#include "ui/kit/Chip.h"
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
                     : params[i].linkChip.isNotEmpty() ? "Shared with " + leaderName()
                                                      : "On expression pedal " + juce::String (params[i].pedal);

            if (params[i].why.isNotEmpty() && r.contains (mouse))
                return params[i].why;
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

        // Gates (U2): Linked to (None, then the earlier gates), the X4's Key and Key filter.
        setVariant (linkBox, Variant::popup);
        linkBox.setTitle ("Linked to");
        linkBox.setTooltip ("Share an earlier gate's detector and Threshold");
        linkBox.onShowPopup = [this]
        {
            const auto index = owner.blockIndex;
            linkBox.opened = { owner.session.getActivePatchId(), index >= 0 ? owner.session.getBlockId (index) : juce::String(), index, linkIds };
        };
        linkBox.onChange = [this]
        {
            if (updating || owner.blockIndex < 0)
                return;

            // The patch, block and items as they were when the menu opened (U1 audit item 1): a pick
            // made after the patch changed under the open menu belongs to the old patch, so does nothing.
            const auto id = linkBox.getSelectedId();
            const auto& opened = linkBox.opened;
            const auto leaderId = id >= 2 && id - 2 < opened.linkIds.size() ? opened.linkIds[id - 2] : juce::String();
            const auto patchId = opened.patchId;
            const auto blockId = opened.blockId;
            const auto index = opened.blockIndex;

            if (patchId.isEmpty() || blockId.isEmpty() || index < 0)
                return;

            // Rebuilds the patch (and may replace this inspector's block): after the menu, if it's still the same block.
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Content> (this), index, leaderId, patchId, blockId]
            {
                if (safe == nullptr)
                    return;

                auto& session = safe->owner.session;

                if (session.getActivePatchId() == patchId && session.getBlockId (index) == blockId && session.linkGate (index, leaderId)
                    && safe != nullptr && safe->owner.onEdited != nullptr)
                    safe->owner.onEdited();
            });
        };
        addChildComponent (linkBox);

        setVariant (keyButton, Variant::popup);
        keyButton.setTitle ("Key");
        keyButton.setWantsKeyboardFocus (false);
        keyButton.setTriggeredOnMouseDown (true);
        keyButton.onClick = [this]
        {
            if (x4 != nullptr && ! isLinked() && owner.onKeyMenu != nullptr)
                owner.onKeyMenu (keyButton);
        };
        addChildComponent (keyButton);
        addChildComponent (keyFilterField);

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
        gate = dynamic_cast<GateBlock*> (block);
        s2 = dynamic_cast<PedalGateBlock*> (block);
        x4 = dynamic_cast<StudioGateBlock*> (block);
        shownGate = {};
        gateRows.clear();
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

                // The X4's own order (SCREENS, Inspector · Studio Gate): Mode, Smart curve, then Key and
                // Key filter (rows of their own), Look-ahead, Stereo. Its key and detector have no field here.
                if (x4 != nullptr)
                {
                    for (const auto* id : { "mode", "smartCurve" })
                        face.push_back (block->findParameter (id));

                    for (const auto* id : { "lookahead", "stereoLink" })
                        setup.push_back (block->findParameter (id));
                }
                else
                {
                    for (auto& p : block->getParameters())
                        if (p->isChoice())
                            (captureChoiceIds().contains (p->getSpec().id) ? withCapture
                                : block->isPresetParameter (*p) ? face : setup).push_back (p.get());
                }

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

                // The X4's key filter and look-ahead time are in their rows above; Threshold and
                // Threshold (Smart) share one row (the mode decides which).
                if (x4 != nullptr && (p->getSpec().id == "keyHp" || p->getSpec().id == "keyLp" || p->getSpec().id == "lookaheadTime"
                                      || p->getSpec().id == "smartOffset"))
                    continue;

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
                    ParamRow row;
                    row.parameter = param;
                    params.push_back (row);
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

        linkBox.setVisible (gate != nullptr);
        keyButton.setVisible (x4 != nullptr);
        keyFilterField.setVisible (x4 != nullptr);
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

            // Gates: the link, the key, the noise floor (relaid out when the words change).
            if (gate != nullptr)
                if (auto st = gateState(); ! (st == shownGate))
                {
                    shownGate = std::move (st);
                    applyGateState();
                    relayout = true;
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
            auto* shown = shownParameter (*p.parameter);
            auto v = shown->getValue();
            const auto pedal = owner.session.getExpressionPedal (owner.blockIndex, shown->getSpec().id);

            // A linked X4's Threshold is its leader's (the bar too).
            if (x4 != nullptr && shownGate.linked && shown->getSpec().id == "threshold")
                v = juce::jlimit (-90.0f, 0.0f, leaderThresholdDb());

            const auto proportion = shown->getSpec().range.convertTo0to1 (juce::jlimit (shown->getSpec().range.start, shown->getSpec().range.end, v));
            const auto gateText = gateValueText (*shown, v);
            auto* label = values[(int) i];

            // Text only when the value moved (a plugin's text comes from the plugin).
            if (force || ! juce::exactlyEqual (v, p.shownValue) || (gateText.isNotEmpty() && gateText != label->getText()))
            {
                p.shownValue = v;

                const auto text = gateText.isNotEmpty() ? gateText : fxType != nullptr ? fxValueText (*p.parameter, v) : display (p.parameter->toText (v));

                if (text != label->getText() && ! label->isBeingEdited())
                    label->setText (text, juce::dontSendNotification);
            }

            // HOT next to Level while the pedal clips (it wins over EXP there).
            const auto hot = pedalEq != nullptr && p.parameter->getSpec().id == "level" && pedalEq->isEnabled() && pedalEq->isHot();

            // A linked gate's Threshold: LINK n (shared with its leader), and the rows its leader decides greyed.
            const auto linkChip = gate != nullptr && shownGate.linked && shown->getSpec().id == "threshold" ? "LINK " + juce::String (shownGate.linkNumber) : juce::String();
            const auto why = gateWhyNot (*shown);

            if (pedal != p.pedal || hot != p.hot || std::abs (proportion - p.proportion) > 0.002f || linkChip != p.linkChip || why != p.why)
            {
                p.pedal = pedal;
                p.hot = hot;
                p.proportion = proportion;
                p.linkChip = linkChip;
                p.why = why;
                label->setAlpha (why.isNotEmpty() ? 0.4f : 1.0f);
                p.chip = hot ? juce::String ("HOT") : linkChip.isNotEmpty() ? linkChip : pedal > 0 ? "EXP " + juce::String (pedal) : juce::String();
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
                if (! choiceBoxes[i]->isVisible())
                    return;   // the X4's Smart curve outside Smart

                keys.push_back ({ choiceParams[(size_t) i]->getSpec().name, row (size::fieldHeight) });
                choiceBoxes[i]->setBounds (keys.back().second);
            };

            // A text row of the gates': its lines (15 px), its help under them (11 px), the label centred on them.
            const auto textRow = [&] (const juce::String& key, juce::StringArray lines, juce::uint32 ink, const juce::String& help,
                                      const juce::String& chip = {}, kit::ChipStyle chipStyle = kit::ChipStyle::exp, int lineH = 15)
            {
                GateRow r;
                r.key = key;
                r.lines = std::move (lines);
                r.colour = ink;
                r.help = help;
                r.chip = chip;
                r.chipStyle = chipStyle;
                // A line wider than the column wraps to two (the X4's "Mode, Range, Attack, Hold, Release").
                auto numLines = 0;

                for (const auto& line : r.lines)
                    numLines += chip.isEmpty() && textWidth (font (type::bodySmall), line) > (float) valueW ? 2 : 1;

                const auto helpLines = help.isEmpty() ? 0 : juce::jmax (1, (int) std::ceil (textWidth (font (type::caption), help) / ((float) valueW - 4.0f)));
                const auto helpH = help.isEmpty() ? 0 : 2 + juce::roundToInt ((float) helpLines * 14.85f);   // 2 px under the lines (the boards)
                r.area = row (lineH * juce::jmax (1, numLines) + helpH);
                gateRows.push_back (r);
            };

            gateRows.clear();

            for (int i = 0; i < faceChoices && i < choiceBoxes.size(); ++i)
                choiceRow (i);

            // The X4's Key (and the key's info line), Key filter.
            if (x4 != nullptr)
            {
                keys.push_back ({ "Key", row (size::fieldHeight) });
                keyButton.setBounds (keys.back().second);

                if (shownGate.keyInfo.isNotEmpty())
                    textRow ({}, { shownGate.keyInfo }, colour::chipAmberText, {});

                keys.push_back ({ "Key filter", row (size::fieldHeight) });
                keyFilterField.setBounds (keys.back().second);
            }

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

            // Gates: Linked to; a follower's Shared, Own and Link; a leader's Followers; the noise floor.
            if (gate != nullptr)
            {
                keys.push_back ({ "Linked to", row (size::fieldHeight) });
                linkBox.setBounds (keys.back().second);
                const auto& st = shownGate;

                if (st.linked)
                {
                    textRow ("Shared", { st.shared }, colour::text, {});
                    textRow ("Own", { st.own }, colour::text, {});
                }

                if (st.problem.isNotEmpty())
                    textRow ("Link", { st.problem }, colour::chipAmberText, {}, "chip", kit::ChipStyle::amber, 16);

                if (! st.followers.isEmpty())
                    textRow ("Followers", st.followers, colour::text, st.followersNote, "LINK " + juce::String (st.linkNumber), kit::ChipStyle::exp, 16);

                if (st.floorShown)
                    textRow ("Noise floor", { st.floorText }, st.frozen ? colour::expChipText : colour::text,
                             st.frozen ? juce::String ("The tuner is open, so tuning notes aren't taken for noise.")
                                       : juce::String ("Learns while you aren't playing; kept for this patch."));
            }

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

        // Capture level's label greys with its field (DSP only); a follower X4's Key, Key filter and Look-ahead.
        const auto greyed = [this] (const juce::String& key)
        {
            if (x4 != nullptr && shownGate.linked && (key == "Key" || key == "Key filter" || key == "Look-ahead"))
                return true;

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

        // The gates' text rows: the label centred on the lines, the lines (a chip before each, Followers),
        // the help under them.
        for (const auto& r : gateRows)
        {
            const auto linesH = r.area.getHeight() - (r.help.isEmpty() ? 0 : 2 + juce::roundToInt (14.85f * std::ceil (textWidth (font (type::caption), r.help) / ((float) r.area.getWidth() - 4.0f))));

            if (r.key.isNotEmpty())
                paint::text (g, r.key, juce::Rectangle<float> ((float) size::inspectorPadX, (float) r.area.getCentreY() - 7.0f, (float) keyWidth(), 14.0f),
                             type::label, colour::textTertiary);

            auto y = (float) r.area.getY();
            const auto lineH = r.chip.isNotEmpty() ? 16.0f : 15.0f;

            for (const auto& line : r.lines)
            {
                auto lineBox = juce::Rectangle<float> ((float) r.area.getX(), y, (float) r.area.getWidth(), lineH);

                if (r.chip == "chip")
                {
                    // The link's problem as an amber chip (README §5).
                    kit::paintChip (g, lineBox.withWidth (kit::chipWidth (line)), line, r.chipStyle);
                }
                else
                {
                    if (r.chip.isNotEmpty())
                    {
                        const auto chipW = kit::chipWidth (r.chip);
                        kit::paintChip (g, lineBox.removeFromLeft (chipW), r.chip, r.chipStyle);
                        lineBox.removeFromLeft (6.0f);
                    }

                    g.setFont (font (type::bodySmall));
                    g.setColour (paint::c (r.colour));
                    const auto wraps = r.chip.isEmpty() && textWidth (font (type::bodySmall), line) > lineBox.getWidth();

                    if (wraps)
                        lineBox.setHeight (30.0f);

                    g.drawFittedText (line, lineBox.toNearestInt(), juce::Justification::topLeft, wraps ? 2 : 1, 1.0f);
                    y += wraps ? 15.0f : 0.0f;
                }

                y += lineH;
            }

            if (r.help.isNotEmpty())
            {
                juce::AttributedString help;
                help.append (r.help, font (type::caption), paint::c (colour::textMuted));
                help.setLineSpacing (14.85f - font (type::caption).getHeight());
                juce::TextLayout layout;
                layout.createLayout (help, (float) r.area.getWidth());
                layout.draw (g, juce::Rectangle<float> ((float) r.area.getX(), (float) r.area.getY() + (float) linesH + 2.0f,
                                                        (float) r.area.getWidth(), 60.0f));
            }

            juce::ignoreUnused (linesH);
        }

        kit::paintSubheader (g, paramsHeader, "PARAMETERS", juce::String (juce::CharPointer_UTF8 ("value \xc2\xb7 pedal")));

        for (size_t i = 0; i < params.size() && i < rowBounds.size(); ++i)
        {
            auto r = rowBounds[i].reduced (size::listPad, 0).toFloat();
            const auto& p = params[i];
            juce::Graphics::ScopedSaveState rowState (g);

            if (p.why.isNotEmpty())
                g.beginTransparencyLayer (0.4f);   // a gate's row that doesn't apply now (the board's 40 %)

            paint::text (g, shownParameter (*p.parameter)->getSpec().name, r.removeFromLeft ((float) paramNameW()), type::body, colour::textSoft);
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

            if (p.why.isNotEmpty())
                g.endTransparencyLayer();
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
        juce::String linkChip, why;   // a gate's: LINK n on a follower's Threshold; why the row is greyed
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

    struct GateState
    {
        juce::StringArray linkNames, linkIds;   // the earlier gates (Linked to's items after None)
        juce::String leaderId;
        bool linked = false, smart = false, floorShown = false, frozen = false;
        juce::String shared, own, problem, problemTip, followersNote;
        juce::StringArray followers;            // their names
        int linkNumber = 0;                     // this group's LINK n (the leader's)
        juce::String floorText, keyName, keyInfo, keyWhy, keyFilter, lookAhead, lookAheadWhy;
        float floorDb = 0.0f;
        bool operator== (const GateState&) const = default;
    };

    /** A text row of the gates' (Shared, Own, Link, Followers, Noise floor, the key's info). */
    struct GateRow
    {
        juce::String key;
        juce::Rectangle<int> area;                 // the value column, all its lines
        juce::StringArray lines;                   // 12 px, one per 15 px line
        juce::uint32 colour = colour::text;
        juce::String help;                         // 11 px muted, under the lines
        juce::String chip;                         // LINK n before each line (Followers), or the problem chip
        kit::ChipStyle chipStyle = kit::ChipStyle::exp;
        bool keyGreyed = false;
    };

    /** The parameter a row shows: the X4's Threshold row is Threshold (Smart) in Smart. */
    Parameter* shownParameter (Parameter& p) const
    {
        if (x4 != nullptr && p.getSpec().id == "threshold" && shownGate.smart)
            return x4->findParameter ("smartOffset");

        return &p;
    }

    juce::String leaderName() const
    {
        const auto* patch = owner.session.getPatch (owner.session.getActivePatchId());
        return patch != nullptr && shownGate.leaderId.isNotEmpty() ? blockNames::nameOf (*patch, shownGate.leaderId) : juce::String ("the leader");
    }

    /** The leader's threshold now, dB (a linked gate's shared Threshold). */
    float leaderThresholdDb() const
    {
        if (auto* l = dynamic_cast<GateBlock*> (owner.session.findActiveBlock (shownGate.leaderId)))
        {
            if (dynamic_cast<PedalGateBlock*> (l) != nullptr)
                return l->getLearnedFloorDb() + PedalGateBlock::offsetDbFor (l->findParameter ("threshold")->getValue());

            const auto smart = juce::roundToInt (l->findParameter ("mode")->getValue()) == (int) StudioGateBlock::Mode::smart;
            return smart ? l->getLearnedFloorDb() + l->findParameter ("smartOffset")->getValue() : l->findParameter ("threshold")->getValue();
        }

        return gate != nullptr ? gate->findParameter ("threshold")->getValue() : 0.0f;
    }

    /** A gate's parameter as its inspector writes it ("4.0 · −66 dB", "3.0 · ~60 ms", "−60.0 dB"); "" = not a gate's. */
    juce::String gateValueText (const Parameter& p, float v) const
    {
        const auto id = p.getSpec().id;
        const juce::String minus (juce::CharPointer_UTF8 ("\xe2\x88\x92"));

        if (s2 != nullptr)
        {
            if (id == "threshold")
                return shownGate.linked && shownGate.leaderId.isNotEmpty()
                     ? juce::String (v, 1) + middot() + "from " + blockNames::nameOf (*owner.session.getPatch (owner.session.getActivePatchId()), shownGate.leaderId)
                     : PedalGateStage::thresholdValueText (v, s2->getLearnedFloorDb());

            if (id == "decay")
                return PedalGateStage::decayValueText (v);
        }

        if (x4 != nullptr)
        {
            if (id == "threshold" && shownGate.linked)
                return juce::String (v, 1).replace ("-", minus) + " dB";

            return StudioGateStage::valueText (p, v);
        }

        return {};
    }

    /** Why a gate's parameter row is greyed ("" = it isn't): the X4's, as its Display look. */
    juce::String gateWhyNot (const Parameter& p) const
    {
        if (x4 == nullptr)
            return {};

        const auto id = p.getSpec().id;
        const auto mode = juce::roundToInt (x4->findParameter ("mode")->getValue());
        const auto smartExpander = mode == (int) StudioGateBlock::Mode::smart && x4->findParameter ("smartCurve")->getValue() >= 0.5f;

        if (shownGate.linked && (id == "threshold" || id == "smartOffset" || id == "hysteresis" || id == "detectorTime"))
            return id == "threshold" || id == "smartOffset" ? "Threshold comes from " + leaderName() + " while this gate follows it"
                                                            : "The detector is " + leaderName() + "'s while this gate follows it";

        if (id == "ratio" && ! (mode == (int) StudioGateBlock::Mode::expander || smartExpander))
            return mode == (int) StudioGateBlock::Mode::smart ? "Ratio is used when the Smart curve is Expander" : "Ratio is used in Expander mode";

        return {};
    }

    bool isLinked() const noexcept
    {
        return gate != nullptr && (gate->getLinkState() == GateBlock::LinkState::following || gate->getLinkState() == GateBlock::LinkState::leaderOff);
    }

    /** The gate's link, key and floor rows as words (README §5, §6). */
    GateState gateState() const
    {
        GateState st;

        if (gate == nullptr || owner.blockIndex < 0)
            return st;

        auto& session = owner.session;
        const auto* patch = session.getPatch (session.getActivePatchId());
        const auto myId = session.getBlockId (owner.blockIndex);
        const auto nameOf = [patch] (const juce::String& id) { return patch != nullptr ? blockNames::nameOf (*patch, id) : id; };

        st.linkIds = session.earlierGates (owner.blockIndex);

        for (const auto& id : st.linkIds)
            st.linkNames.add (nameOf (id));

        st.leaderId = session.getBlockRef (owner.blockIndex, "linkTo");
        st.linked = isLinked();
        const auto leaderName = st.leaderId.isNotEmpty() ? nameOf (st.leaderId) : juce::String();

        // LINK n: the groups in chain order, numbered by their leaders (a gate with followers).
        // LINK n: the shared rule (the chain tiles' marks use it too).
        const auto groupOf = [patch] (const juce::String& memberId) { return patch != nullptr ? blockNames::linkGroup (*patch, memberId) : 0; };

        if (st.linked)
        {
            st.shared = "Detector and Threshold";
            st.own = s2 != nullptr ? "Mode (" + s2->findParameter ("soft")->toText (s2->findParameter ("soft")->getValue()) + "), Decay"
                                   : juce::String ("Mode, Range, Attack, Hold, Release");
            st.linkNumber = groupOf (st.leaderId);
        }

        st.problem = gate->getLinkInfo();

        if (gate->getLinkState() == GateBlock::LinkState::leaderOff)
            st.problemTip = (leaderName.isNotEmpty() ? leaderName : juce::String ("The leader")) + " is off, so this gate uses its own detector with the last shared Threshold.";

        // A leader: its followers, by name.
        if (patch != nullptr)
            for (const auto i : blockNames::chainOrder (*patch))
                if (const auto* f = patch->blockAt (i); f != nullptr && f->refs.count ("linkTo") > 0 && f->refs.at ("linkTo") == myId)
                    st.followers.add (nameOf (f->id));

        if (! st.followers.isEmpty())
        {
            st.linkNumber = groupOf (myId);
            st.followersNote = "Follows this gate's detector and Threshold.";
        }

        // The noise floor: the S2's, the X4's in Smart (not on a follower: the leader's detector decides).
        st.smart = x4 != nullptr && juce::roundToInt (x4->findParameter ("mode")->getValue()) == (int) StudioGateBlock::Mode::smart;
        st.floorShown = (s2 != nullptr || st.smart) && ! (x4 != nullptr && st.linked);
        st.frozen = gate->isFrozenByTuner();
        st.floorDb = std::round (gate->getLearnedFloorDb() * 10.0f) / 10.0f;

        if (st.floorShown)
            st.floorText = juce::String (st.floorDb, 1).replace ("-", juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"))) + " dB" + middot()
                           + (st.frozen ? "learning frozen" : "learned");

        if (x4 != nullptr)
        {
            st.keyName = st.linked ? "From " + leaderName : owner.getKeyName != nullptr ? owner.getKeyName() : juce::String();
            st.keyWhy = st.linked ? "The detector is " + leaderName + "'s while this gate follows it" : juce::String();
            st.keyInfo = st.linked ? juce::String() : gate->getKeyInfo();
            st.keyFilter = "HP " + StudioGateStage::valueText (*x4->findParameter ("keyHp"), x4->findParameter ("keyHp")->getValue())
                           + middot() + "LP " + StudioGateStage::valueText (*x4->findParameter ("keyLp"), x4->findParameter ("keyLp")->getValue());
            const auto laOn = x4->findParameter ("lookahead")->getValue() >= 0.5f;
            st.lookAhead = st.linked ? juce::String ("Off (linked)")
                         : laOn ? "On" + middot() + StudioGateStage::valueText (*x4->findParameter ("lookaheadTime"), x4->findParameter ("lookaheadTime")->getValue()) + " (adds latency)"
                                : juce::String ("Off");
            st.lookAheadWhy = st.linked ? "While this gate follows " + leaderName + " it uses the leader's timing: its own look-ahead is off" : juce::String();
        }

        return st;
    }

    /** Applies the gate's words to its fields (on a change). */
    void applyGateState()
    {
        const auto& st = shownGate;
        const juce::ScopedValueSetter<bool> guard (updating, true);

        linkIds = st.linkIds;
        linkBox.clear (juce::dontSendNotification);
        linkBox.addItem ("None", 1);

        if (! st.linkNames.isEmpty())
            linkBox.addSectionHeading ("Earlier gates");   // fx-gate-linked-menu (later gates aren't offered)

        for (int i = 0; i < st.linkNames.size(); ++i)
            linkBox.addItem (st.linkNames[i], i + 2);

        const auto at = st.linkIds.indexOf (st.leaderId);
        linkBox.setSelectedId (st.leaderId.isEmpty() ? 1 : at >= 0 ? at + 2 : 1, juce::dontSendNotification);

        if (st.leaderId.isNotEmpty() && at < 0)   // a link the menu can't offer (a later gate): its name, as the show has it
            linkBox.setText (st.problem.isNotEmpty() ? st.problem : st.leaderId, juce::dontSendNotification);

        if (x4 != nullptr)
        {
            keyButton.setButtonText (st.keyName);
            keyButton.setTooltip (st.keyWhy.isNotEmpty() ? st.keyWhy
                                  : "What the gate listens to: its own input, the clean guitar, another input of the interface, or a block earlier in the chain");
            keyButton.setAlpha (st.keyWhy.isNotEmpty() ? 0.45f : 1.0f);
            keyFilterField.set (st.keyFilter, colour::text);
            keyFilterField.setAlpha (st.keyWhy.isNotEmpty() ? 0.45f : 1.0f);

            // Look-ahead's field says its time, or that a follower's is off.
            for (int i = 0; i < (int) choiceParams.size() && i < choiceBoxes.size(); ++i)
                if (choiceParams[(size_t) i]->getSpec().id == "lookahead")
                {
                    auto& box = *choiceBoxes[i];
                    box.changeItemText (2, st.linked ? juce::String ("On") : st.lookAhead.startsWith ("On") ? st.lookAhead : juce::String ("On"));
                    box.changeItemText (1, st.linked ? st.lookAhead : juce::String ("Off"));
                    box.setSelectedId (st.linked ? 1 : choiceParams[(size_t) i]->getChoiceIndex() + 1, juce::dontSendNotification);
                    box.setEnabled (! st.linked);
                    box.setAlpha (st.linked ? 0.45f : 1.0f);
                    box.setTooltip (st.lookAheadWhy);
                }
                else if (choiceParams[(size_t) i]->getSpec().id == "smartCurve")
                {
                    choiceBoxes[i]->setVisible (st.smart);
                    choiceBoxes[i]->setTooltip ("How Smart turns the noise down: Gate mutes by Range, Expander turns it down by the Ratio");
                }
        }
    }

    /** Plugin blocks: a wider key column ("Stomp switch" on one line), as on the board. */
    int keyWidth() const noexcept
    {
        return fxType != nullptr ? fx::size::inspectorLabelW : plugin != nullptr ? size::inspectorPluginKeyW : size::inspectorKeyW;
    }

    // FX Units' PARAMETERS columns (fx-g7-on: name 50, bar 82, value 60, chip 40 in 250).
    // The S2's (name 64, value 88: "4.0 · −66 dB") and the X4's (name 118, value 64, the chip column only when linked).
    int paramNameW() const noexcept  { return s2 != nullptr ? 64 : x4 != nullptr ? 118 : fxType != nullptr ? 50 : size::inspectorNameW; }
    int paramValueW() const noexcept { return s2 != nullptr ? 88 : x4 != nullptr ? 64 : fxType != nullptr ? 60 : size::meterValueW; }
    int paramChipW() const noexcept  { return x4 != nullptr && ! shownGate.linked ? 0 : fxType != nullptr ? 40 : size::inspectorChipW; }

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

    // Gates (U2): what the link and the key rows show, compared on the UI timer.
    GateBlock* gate = nullptr;
    PedalGateBlock* s2 = nullptr;
    StudioGateBlock* x4 = nullptr;

    GateState shownGate;
    juce::StringArray linkIds;
    /** Linked to: remembers what its menu was opened on (patch, block, the earlier gates' ids). */
    struct LinkBox final : juce::ComboBox
    {
        struct Opened
        {
            juce::String patchId, blockId;
            int blockIndex = -1;
            juce::StringArray linkIds;
        } opened;

        std::function<void()> onShowPopup;

        void showPopup() override
        {
            if (onShowPopup != nullptr)
                onShowPopup();

            juce::ComboBox::showPopup();
        }
    };

    LinkBox linkBox;
    juce::TextButton keyButton;

    std::vector<GateRow> gateRows;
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
    CharacterField keyFilterField;   // the X4's "HP Off · LP Off" (set in the Display look or the Rack)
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
