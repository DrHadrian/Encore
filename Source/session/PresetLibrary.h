// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_core/juce_core.h>

#include <map>
#include <optional>
#include <vector>

namespace encore
{

/** This computer's user presets for the FX Units (U1, fx-g7-README §5;
    MODULES-PLAN §3.1): one file per preset, in a folder per block type
    (<app data>/Encore/presets/pedalEq/), so a preset saved in one show can be
    picked in another. A show keeps its own copy of each user preset its
    patches use (ShowModel::presets); this library is for picking.

    A preset is a name and parameter values (the block's preset parameters).
    Names are compared ignoring case, as file names are on Windows; the file
    name is the name made legal, and the name inside the file is the real one.
    Files are written whole (via a temporary file). A damaged or unreadable
    file is skipped, with a log line, and never stops a list.

    Message thread or a background job: it reads and writes files. Never the
    audio thread. */
class PresetLibrary
{
public:
    /** `folder` holds one subfolder per block type. */
    explicit PresetLibrary (juce::File folder);

    const juce::File& getFolder() const noexcept { return folder; }

    struct Preset
    {
        juce::String name;
        std::map<juce::String, float> values;

        bool operator== (const Preset&) const = default;
    };

    /** Every preset of a block type, A–Z (natural order). */
    std::vector<Preset> loadAll (const juce::String& blockType) const;

    std::optional<Preset> load (const juce::String& blockType, const juce::String& name) const;
    bool exists (const juce::String& blockType, const juce::String& name) const;

    /** Writes a preset, replacing the one with that name (ignoring case). */
    juce::Result save (const juce::String& blockType, const Preset&);

    /** Renames a preset's file and the name in it. Fails if `to` is taken
        by another preset, or `from` doesn't exist. */
    juce::Result rename (const juce::String& blockType, const juce::String& from, const juce::String& to);

    /** Deletes a preset's file (it can't be undone: the UI asks first). */
    juce::Result remove (const juce::String& blockType, const juce::String& name);

    /** The longest name the library takes (the Save dialog limits typing to it). */
    static constexpr int maxNameLength = 64;

private:
    juce::File typeFolder (const juce::String& blockType) const;

    /** The file holding a preset of this name (ignoring case), if any. */
    juce::File findFile (const juce::String& blockType, const juce::String& name) const;

    juce::File folder;
};

} // namespace encore
