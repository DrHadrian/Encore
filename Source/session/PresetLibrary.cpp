// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "session/PresetLibrary.h"
#include "model/ShowModel.h"

#include <algorithm>

namespace encore
{

namespace
{
    constexpr auto extension = ".encore-preset";
    constexpr auto format = "encore-preset";

    juce::String toText (const juce::String& blockType, const PresetLibrary::Preset& preset)
    {
        auto* root = new juce::DynamicObject();
        root->setProperty ("format", format);
        root->setProperty ("formatVersion", 1);
        root->setProperty ("type", presetTypeOf (blockType));   // "studioGate" for the X4 whatever its type id
        root->setProperty ("name", preset.name);

        auto* values = new juce::DynamicObject();

        for (const auto& [id, value] : preset.values)
            values->setProperty (juce::Identifier (id), value);

        root->setProperty ("values", juce::var (values));
        return juce::JSON::toString (juce::var (root), juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::multiLine));
    }

    /** A preset file's contents, or nothing (with a log line) if it's damaged
        or another type's. */
    std::optional<PresetLibrary::Preset> fromFile (const juce::File& file, const juce::String& blockType)
    {
        juce::var root;

        if (const auto result = juce::JSON::parse (file.loadFileAsString(), root);
            result.failed() || ! root.isObject() || root.getProperty ("format", {}).toString() != format)
        {
            juce::Logger::writeToLog ("Presets: skipped " + file.getFullPathName() + " (not a readable preset file)");
            return std::nullopt;
        }

        PresetLibrary::Preset preset;
        preset.name = root.getProperty ("name", {}).toString().trim();

        if (preset.name.isEmpty() || presetTypeOf (root.getProperty ("type", {}).toString()) != presetTypeOf (blockType))
        {
            juce::Logger::writeToLog ("Presets: skipped " + file.getFullPathName() + " (no name, or another unit's)");
            return std::nullopt;
        }

        if (auto* values = root.getProperty ("values", {}).getDynamicObject())
            for (const auto& v : values->getProperties())
                if (v.value.isDouble() || v.value.isInt() || v.value.isInt64())
                    preset.values[v.name.toString()] = (float) (double) v.value;

        return preset;
    }
}

PresetLibrary::PresetLibrary (juce::File f) : folder (std::move (f)) {}

juce::File PresetLibrary::typeFolder (const juce::String& blockType) const
{
    return folder.getChildFile (juce::File::createLegalFileName (presetTypeOf (blockType)));
}

juce::File PresetLibrary::findFile (const juce::String& blockType, const juce::String& name) const
{
    const auto dir = typeFolder (blockType);

    // Usually the legal form of the name; a name made legal the same way as
    // another's ("A/B", "A_B") lives in a numbered file, so look inside too.
    const auto likely = dir.getChildFile (juce::File::createLegalFileName (name) + extension);

    if (likely.existsAsFile())
        if (const auto p = fromFile (likely, blockType); p && p->name.equalsIgnoreCase (name))
            return likely;

    for (const auto& file : dir.findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension))
        if (const auto p = fromFile (file, blockType); p && p->name.equalsIgnoreCase (name))
            return file;

    return {};
}

std::vector<PresetLibrary::Preset> PresetLibrary::loadAll (const juce::String& blockType) const
{
    std::vector<Preset> all;

    for (const auto& file : typeFolder (blockType).findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension))
        if (auto p = fromFile (file, blockType))
            if (std::none_of (all.begin(), all.end(), [&] (const Preset& q) { return q.name.equalsIgnoreCase (p->name); }))
                all.push_back (std::move (*p));

    std::sort (all.begin(), all.end(), [] (const Preset& a, const Preset& b) { return a.name.compareNatural (b.name) < 0; });
    return all;
}

std::optional<PresetLibrary::Preset> PresetLibrary::load (const juce::String& blockType, const juce::String& name) const
{
    if (const auto file = findFile (blockType, name); file != juce::File())
        return fromFile (file, blockType);

    return std::nullopt;
}

bool PresetLibrary::exists (const juce::String& blockType, const juce::String& name) const
{
    return findFile (blockType, name) != juce::File();
}

juce::Result PresetLibrary::save (const juce::String& blockType, const Preset& preset)
{
    const auto name = preset.name.trim();

    if (name.isEmpty() || name.length() > maxNameLength)
        return juce::Result::fail ("A preset needs a name of 1 to " + juce::String (maxNameLength) + " characters");

    const auto dir = typeFolder (blockType);

    if (! dir.isDirectory() && ! dir.createDirectory())
        return juce::Result::fail ("Couldn't make the preset folder " + dir.getFullPathName());

    auto file = findFile (blockType, name);

    if (file == juce::File())
        file = dir.getChildFile (juce::File::createLegalFileName (name) + extension).getNonexistentSibling (false);

    auto toWrite = preset;
    toWrite.name = name;
    juce::TemporaryFile temp (file);

    if (! temp.getFile().replaceWithText (toText (blockType, toWrite)) || ! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("Couldn't write " + file.getFullPathName());

    return juce::Result::ok();
}

juce::Result PresetLibrary::rename (const juce::String& blockType, const juce::String& from, const juce::String& to)
{
    const auto newName = to.trim();
    auto preset = load (blockType, from);

    if (! preset)
        return juce::Result::fail ("There's no preset \"" + from + "\" on this computer");

    if (newName.isEmpty() || newName.length() > maxNameLength)
        return juce::Result::fail ("A preset needs a name of 1 to " + juce::String (maxNameLength) + " characters");

    if (! newName.equalsIgnoreCase (from) && exists (blockType, newName))
        return juce::Result::fail ("A preset with this name already exists");

    // Write the new one, then remove the old file (a crash in between leaves both, never neither).
    const auto oldFile = findFile (blockType, from);
    const auto newFile = typeFolder (blockType).getChildFile (juce::File::createLegalFileName (newName) + extension);
    preset->name = newName;

    if (newFile != oldFile)
    {
        const auto target = newFile.existsAsFile() ? newFile.getNonexistentSibling (false) : newFile;
        juce::TemporaryFile temp (target);

        if (! temp.getFile().replaceWithText (toText (blockType, *preset)) || ! temp.overwriteTargetFileWithTemporary())
            return juce::Result::fail ("Couldn't write " + target.getFullPathName());

        oldFile.deleteFile();
        return juce::Result::ok();
    }

    return save (blockType, *preset);   // only the case changed
}

juce::Result PresetLibrary::remove (const juce::String& blockType, const juce::String& name)
{
    const auto file = findFile (blockType, name);

    if (file == juce::File())
        return juce::Result::fail ("There's no preset \"" + name + "\" on this computer");

    return file.deleteFile() ? juce::Result::ok() : juce::Result::fail ("Couldn't delete " + file.getFullPathName());
}

} // namespace encore
