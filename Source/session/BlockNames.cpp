// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "session/BlockNames.h"

#include "session/PatchBuilder.h"

namespace encore::blockNames
{

juce::String typeName (const BlockModel& block)
{
    if (block.type == "plugin")
        return block.plugin.name.isNotEmpty() ? block.plugin.name : juce::String ("Plugin");

    if (block.type == "nam")       return "Amp";
    if (block.type == "cab")       return "Cab";
    if (block.type == splitBlockType) return "Split";
    if (block.type == mergeBlockType) return "Merge";

    for (const auto& type : getBlockTypes())
        if (type.id == block.type)
            return type.displayName;

    return block.type;
}

namespace
{
    enum class Region { beforeSplit, pathA, pathB, afterMerge };

    Region regionOf (const PatchModel& patch, int index)
    {
        const auto split = patch.splitIndex(), merge = patch.mergeIndex();
        const auto numMain = (int) patch.mainLane().blocks.size();

        if (split < 0)
            return Region::beforeSplit;

        if (index >= numMain)
            return Region::pathB;

        if (index <= split)
            return Region::beforeSplit;

        return merge < 0 || index < merge ? Region::pathA : Region::afterMerge;
    }
}

std::vector<int> chainOrder (const PatchModel& patch)
{
    std::vector<int> order;
    const auto count = patch.numBlocks();
    const auto numMain = (int) patch.mainLane().blocks.size();
    const auto merge = patch.mergeIndex();
    const auto pathBAt = patch.hasSplit() ? (merge >= 0 ? merge : numMain) : numMain;

    for (int i = 0; i < juce::jmin (pathBAt, numMain); ++i)
        order.push_back (i);

    for (int i = numMain; i < count; ++i)
        order.push_back (i);

    for (int i = pathBAt; i < numMain; ++i)
        order.push_back (i);

    return order;
}

std::map<juce::String, juce::String> forPatch (const PatchModel& patch)
{
    std::map<juce::String, int> perType, seen;
    std::map<juce::String, juce::String> names;
    const auto order = chainOrder (patch);

    for (const auto index : order)
        if (const auto* block = patch.blockAt (index))
            ++perType[typeName (*block)];

    for (const auto index : order)
        if (const auto* block = patch.blockAt (index))
        {
            const auto name = typeName (*block);
            names[block->id] = perType[name] > 1 ? name + " " + juce::String (++seen[name]) : name;
        }

    return names;
}

juce::String nameOf (const PatchModel& patch, const juce::String& blockId)
{
    const auto names = forPatch (patch);
    const auto found = names.find (blockId);
    return found != names.end() ? found->second : juce::String();
}

bool isEarlier (const PatchModel& patch, int earlier, int later)
{
    const auto count = patch.numBlocks();

    if (! juce::isPositiveAndBelow (earlier, count) || ! juce::isPositiveAndBelow (later, count) || earlier == later)
        return false;

    const auto a = regionOf (patch, earlier), b = regionOf (patch, later);

    switch (b)
    {
        case Region::beforeSplit: return a == Region::beforeSplit && earlier < later;
        case Region::pathA:       return a == Region::beforeSplit || (a == Region::pathA && earlier < later);
        case Region::pathB:       return a == Region::beforeSplit || (a == Region::pathB && earlier < later);
        case Region::afterMerge:  return a != Region::afterMerge || earlier < later;
    }

    return false;
}

int linkGroup (const PatchModel& patch, const juce::String& blockId)
{
    const auto linkOf = [&patch] (int i) -> juce::String
    {
        const auto* b = patch.blockAt (i);
        const auto it = b != nullptr ? b->refs.find ("linkTo") : std::map<juce::String, juce::String>::const_iterator();
        return b != nullptr && it != b->refs.end() ? it->second : juce::String();
    };

    // The leader this block's group belongs to: itself if something links to it, else its own leader.
    juce::String leader;

    for (int i = 0; i < patch.numBlocks() && leader.isEmpty(); ++i)
        if (linkOf (i) == blockId)
            leader = blockId;

    for (int i = 0; i < patch.numBlocks() && leader.isEmpty(); ++i)
        if (const auto* b = patch.blockAt (i); b != nullptr && b->id == blockId)
            leader = linkOf (i);

    if (leader.isEmpty())
        return 0;

    int n = 0;

    for (const auto i : chainOrder (patch))
    {
        const auto* b = patch.blockAt (i);
        bool leads = false;

        for (int j = 0; b != nullptr && j < patch.numBlocks() && ! leads; ++j)
            leads = linkOf (j) == b->id;

        if (leads)
        {
            ++n;

            if (b->id == leader)
                return n;
        }
    }

    return 0;
}

} // namespace encore::blockNames
