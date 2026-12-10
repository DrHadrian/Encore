// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

// FX Unit presets and Remove capture (U1, docs/design/reference/fx-g7-README.md
// §5 and §7): ShowSession's preset edits, apart from the rest of the session.
// Message thread: they read and write the show model and, through
// PresetLibrary, this computer's files. Never the audio thread.

#include "session/ShowSession.h"

#include "engine/core/FactoryPresets.h"

namespace encore
{

namespace
{
    const juce::String factoryPrefix ("factory:"), userPrefix ("user:");

    juce::String userName (const juce::String& ref)  { return ref.startsWith (userPrefix) ? ref.substring (userPrefix.length()) : juce::String(); }
    juce::String factoryId (const juce::String& ref) { return ref.startsWith (factoryPrefix) ? ref.substring (factoryPrefix.length()) : juce::String(); }

    /** Every preset parameter of the block at its default, then `values` on
        top (clamped to each range), as a factory preset sets the whole sound. */
    std::map<juce::String, float> wholePreset (const Block& block, const std::map<juce::String, float>& values)
    {
        std::map<juce::String, float> all;

        for (const auto& p : block.getParameters())
        {
            if (! block.isPresetParameter (*p))
                continue;

            const auto& spec = p->getSpec();
            const auto it = values.find (spec.id);
            all[spec.id] = spec.range.snapToLegalValue (it != values.end() ? it->second : spec.defaultValue);
        }

        return all;
    }

    /** The block's preset parameters as they are: the live value, or the
        saved one for a parameter on an expression pedal (where the pedal is
        isn't the sound that was set). */
    std::map<juce::String, float> currentPresetValues (const Block& live, const BlockModel& model)
    {
        std::map<juce::String, float> values;

        for (const auto& p : live.getParameters())
        {
            if (! live.isPresetParameter (*p))
                continue;

            const auto& id = p->getSpec().id;
            const auto saved = model.params.find (id);
            values[id] = model.expression.count (id) > 0 && saved != model.params.end() ? saved->second : p->getValue();
        }

        return values;
    }

    /** Half a step: 0.05 for a value shown with one decimal (the G7's dB);
        a choice must match exactly. */
    bool sameValue (const Parameter& p, float a, float b)
    {
        if (p.isChoice())
            return juce::roundToInt (a) == juce::roundToInt (b);

        return std::abs (a - b) <= 0.5f * std::pow (10.0f, (float) -juce::jmax (0, p.getSpec().decimals)) + 1.0e-6f;
    }
}

juce::String ShowSession::getBlockPreset (int blockIndex) const
{
    const auto* patch = findPatchForKey (activePatchId);
    const auto* block = patch != nullptr ? patch->blockAt (blockIndex) : nullptr;
    return block != nullptr ? block->preset : juce::String();
}

Block* ShowSession::findActiveBlock (const juce::String& blockId) const
{
    const auto* patch = findPatchForKey (activePatchId);
    const auto it = chains.find (activePatchId);

    if (patch == nullptr || it == chains.end() || it->second == nullptr || blockId.isEmpty())
        return nullptr;

    const auto& blocks = it->second->getBlocks();

    for (int i = 0; i < patch->numBlocks() && i < (int) blocks.size(); ++i)
        if (const auto* b = patch->blockAt (i); b != nullptr && b->id == blockId)
            return blocks[(size_t) i].get();

    return nullptr;
}

juce::String ShowSession::getBlockId (int blockIndex) const
{
    const auto* patch = findPatchForKey (activePatchId);
    const auto* block = patch != nullptr ? patch->blockAt (blockIndex) : nullptr;
    return block != nullptr ? block->id : juce::String();
}

bool ShowSession::isPresetEdited (int blockIndex) const
{
    const auto* patch = findPatchForKey (activePatchId);
    const auto* model = patch != nullptr ? patch->blockAt (blockIndex) : nullptr;
    const auto it = chains.find (activePatchId);

    if (model == nullptr || model->preset.isEmpty() || it == chains.end()
        || ! juce::isPositiveAndBelow (blockIndex, (int) it->second->getBlocks().size()))
        return false;

    const auto& live = *it->second->getBlocks()[(size_t) blockIndex];
    std::map<juce::String, float> reference;

    if (const auto id = factoryId (model->preset); id.isNotEmpty())
    {
        if (const auto* preset = presets::find (live, id))
            reference = presets::valuesFor (live, *preset);
    }
    else if (const auto* copy = show.findPreset (model->type, userName (model->preset)))
    {
        reference = wholePreset (live, *copy);
    }

    if (reference.empty())
        return false;   // a preset this build doesn't have: nothing to compare with

    const auto current = currentPresetValues (live, *model);

    for (const auto& p : live.getParameters())
    {
        if (! live.isPresetParameter (*p))
            continue;

        const auto& id = p->getSpec().id;
        const auto a = current.find (id);
        const auto b = reference.find (id);

        if (a != current.end() && b != reference.end() && ! sameValue (*p, a->second, b->second))
            return true;
    }

    return false;
}

bool ShowSession::pickPreset (int blockIndex, const juce::String& presetRef, const PresetLibrary& library)
{
    captureAll();
    auto* patch = findPatchForKey (activePatchId);
    auto* model = patch != nullptr ? patch->blockAt (blockIndex) : nullptr;
    const auto it = chains.find (activePatchId);

    if (model == nullptr || ! isNewModuleBlockType (model->type) || it == chains.end()
        || ! juce::isPositiveAndBelow (blockIndex, (int) it->second->getBlocks().size()))
        return false;

    auto& live = *it->second->getBlocks()[(size_t) blockIndex];
    std::map<juce::String, float> values;

    if (const auto id = factoryId (presetRef); id.isNotEmpty())
    {
        if (const auto* preset = presets::find (live, id))
            values = presets::valuesFor (live, *preset);
    }
    else if (const auto name = userName (presetRef); name.isNotEmpty())
    {
        if (const auto fromLibrary = library.load (model->type, name))
        {
            values = wholePreset (live, fromLibrary->values);
            show.presets[presetTypeOf (model->type)][name] = values;   // the show's copy is the version picked
        }
        else if (const auto* copy = show.findPreset (model->type, name))
        {
            values = wholePreset (live, *copy);
        }
    }

    if (values.empty())
        return false;

    for (const auto& [id, value] : values)
        model->params[id] = value;

    model->preset = presetRef;
    applyParameters (*model, live);
    changed (true);
    return true;
}

bool ShowSession::backToPreset (int blockIndex)
{
    captureAll();
    auto* patch = findPatchForKey (activePatchId);
    auto* model = patch != nullptr ? patch->blockAt (blockIndex) : nullptr;
    const auto it = chains.find (activePatchId);

    if (model == nullptr || model->preset.isEmpty() || it == chains.end()
        || ! juce::isPositiveAndBelow (blockIndex, (int) it->second->getBlocks().size()))
        return false;

    auto& live = *it->second->getBlocks()[(size_t) blockIndex];
    std::map<juce::String, float> values;

    if (const auto id = factoryId (model->preset); id.isNotEmpty())
    {
        if (const auto* preset = presets::find (live, id))
            values = presets::valuesFor (live, *preset);
    }
    else if (const auto* copy = show.findPreset (model->type, userName (model->preset)))
    {
        values = wholePreset (live, *copy);
    }

    if (values.empty())
        return false;

    for (const auto& [id, value] : values)
        model->params[id] = value;

    applyParameters (*model, live);
    changed (true);
    return true;
}

juce::Result ShowSession::savePreset (int blockIndex, const juce::String& name, PresetLibrary& library)
{
    captureAll();
    auto* patch = findPatchForKey (activePatchId);
    auto* model = patch != nullptr ? patch->blockAt (blockIndex) : nullptr;
    const auto it = chains.find (activePatchId);

    if (model == nullptr || ! isNewModuleBlockType (model->type) || it == chains.end()
        || ! juce::isPositiveAndBelow (blockIndex, (int) it->second->getBlocks().size()))
        return juce::Result::fail ("This block has no presets");

    const auto& live = *it->second->getBlocks()[(size_t) blockIndex];
    const PresetLibrary::Preset preset { name.trim(), currentPresetValues (live, *model) };

    if (const auto written = library.save (model->type, preset); written.failed())
        return written;

    // A name that differs only in case from one in the show takes that one's place.
    auto& copies = show.presets[presetTypeOf (model->type)];

    for (auto copy = copies.begin(); copy != copies.end();)
        copy = copy->first.equalsIgnoreCase (preset.name) && copy->first != preset.name ? copies.erase (copy) : std::next (copy);

    copies[preset.name] = preset.values;
    model->preset = userPrefix + preset.name;
    changed (true);
    return juce::Result::ok();
}

juce::Result ShowSession::renamePreset (const juce::String& blockType, const juce::String& from, const juce::String& to,
                                        PresetLibrary& library)
{
    const auto newName = to.trim();

    // A name only this show keeps (its copy of a preset not on this computer)
    // is taken too, so the rename can't overwrite it (U1 audit).
    if (! newName.equalsIgnoreCase (from))
        if (const auto type = show.presets.find (presetTypeOf (blockType)); type != show.presets.end())
            for (const auto& [name, values] : type->second)
                if (name.equalsIgnoreCase (newName))
                    return juce::Result::fail ("A preset with this name already exists");

    if (library.exists (blockType, from))
        if (const auto renamed = library.rename (blockType, from, newName); renamed.failed())
            return renamed;

    // The show's blocks (both sets) and its copy follow.
    const auto oldRef = userPrefix + from, newRef = userPrefix + newName;
    auto touched = false;

    show.forEachPatch ([&] (PatchModel& p)
    {
        for (auto& lane : p.lanes)
            for (auto& b : lane.blocks)
                if (presetTypeOf (b.type) == presetTypeOf (blockType))
                    for (auto* ref : { &b.preset, &b.compare.otherPreset })
                        if (ref->equalsIgnoreCase (oldRef))
                        {
                            *ref = newRef;
                            touched = true;
                        }
    });

    if (auto type = show.presets.find (presetTypeOf (blockType)); type != show.presets.end())
        for (auto copy = type->second.begin(); copy != type->second.end(); ++copy)
            if (copy->first.equalsIgnoreCase (from))
            {
                auto values = copy->second;
                type->second.erase (copy);
                type->second[newName] = std::move (values);
                touched = true;
                break;
            }

    if (touched)
        changed (true);

    return juce::Result::ok();
}

juce::Result ShowSession::keepPresetOnComputer (const juce::String& blockType, const juce::String& name, PresetLibrary& library)
{
    const auto* copy = show.findPreset (blockType, name);

    if (copy == nullptr)
        return juce::Result::fail ("This show has no preset \"" + name + "\"");

    return library.save (blockType, { name, *copy });
}

juce::Result ShowSession::deletePreset (const juce::String& blockType, const juce::String& name, PresetLibrary& library)
{
    return library.remove (blockType, name);
}

std::map<juce::String, std::map<juce::String, float>> ShowSession::getShowPresets (const juce::String& blockType) const
{
    if (const auto type = show.presets.find (presetTypeOf (blockType)); type != show.presets.end())
        return type->second;

    return {};
}

bool ShowSession::removeBlockFile (int blockIndex)
{
    const auto it = chains.find (activePatchId);

    if (it == chains.end() || ! juce::isPositiveAndBelow (blockIndex, (int) it->second->getBlocks().size())
        || ! it->second->getBlocks()[(size_t) blockIndex]->unloadFile())
        return false;

    // Captured after the unload (it records ""), and looked up after the
    // capture: captureAll rebuilds the patch's blocks, so a pointer taken
    // before it would dangle.
    captureAll();
    auto* patch = findPatchForKey (activePatchId);

    if (auto* model = patch != nullptr ? patch->blockAt (blockIndex) : nullptr)
        model->file.clear();

    changed (true);
    return true;
}

} // namespace encore
