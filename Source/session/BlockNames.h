// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "model/ShowModel.h"

#include <map>
#include <vector>

namespace encore::blockNames
{

/** Blocks named by their type (GATE-PLAN decision 40, U2): "Pedal Gate",
    "Cab", a plugin's own name ("Overdrive"), numbered in chain order only
    when the patch has more than one of that type ("Pedal Gate 1", "Pedal
    Gate 2"). The one place these names are made: the key menu's EARLIER
    BLOCKS, Linked to ▾, the link marks, "· from Pedal Gate 1", the follower
    texts and the chain tiles' accessible names all use it.

    Pure functions of the model, message thread (they build strings). */

/** The name of a block's type, unnumbered. */
juce::String typeName (const BlockModel&);

/** The patch's block indexes (as PatchModel::blockAt numbers them: the main
    lane, then path B) in signal order: before the split, path A, path B,
    after the merge. */
std::vector<int> chainOrder (const PatchModel&);

/** Every block's name by its id. */
std::map<juce::String, juce::String> forPatch (const PatchModel&);

/** One block's name ("" when the patch has no block with that id). */
juce::String nameOf (const PatchModel&, const juce::String& blockId);

/** Whether the block at `earlier` runs before the block at `later` and feeds
    it (indexes as blockAt), as the engine decides it (Chain::isEarlier): path
    B doesn't count path A as earlier. Only such blocks can key or lead a gate
    (GATE-PLAN decision 10). */
bool isEarlier (const PatchModel&, int earlier, int later);

/** A gate's link group (U2, link marks "LINK 1"): groups are numbered by their
    leaders (a gate another gate links to) in chain order. For a leader its own
    number, for a follower its leader's; 0 when it isn't linked. */
int linkGroup (const PatchModel&, const juce::String& blockId);

} // namespace encore::blockNames
