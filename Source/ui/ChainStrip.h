// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "engine/core/Chain.h"
#include "session/ShowSession.h"
#include "ui/kit/GearPlaceholder.h"
#include "ui/kit/PedalEqFace.h"
#include "ui/kit/PedalGateFace.h"
#include "ui/StudioGateTile.h"
#include "ui/kit/UtilityTile.h"
#include "ui/kit/Pane.h"

namespace encore
{

/** The patch's signal chain as a row of tiles, left to right (Helix/MainStage
    style): IN, the blocks, "+", and OUT at the right end. With split paths
    the blocks between SPLIT and MERGE sit in two rows, path A over path B
    (NEW-FEATURES-M10-M11 §B.3). Click a tile to edit it below; right-click
    to move (also between the paths), insert or remove; the "+" tile adds a
    block at the end. Message thread only. Looks: docs/design/SCREENS.md
    §4.3: gear placeholders on a board, the selected one outlined. */
class ChainStrip final : public kit::Pane
{
public:
    /** A gate's link mark (its group's number, amber while its leader is off); "" = none. */
    struct LinkMark { juce::String number; bool amber = false; };
    LinkMark linkMarkFor (int index) const;

    explicit ChainStrip (ShowSession& session);

    /** The live chain to show (null while none). Keeps the selection if possible. */
    void setChain (Chain* chain);
    Chain* getChain() const noexcept { return chain; }

    /** A block's index (as the chain's: main lane, then path B), or the IN
        or OUT tile (milestone 11). */
    static constexpr int inputSelected = -2, outputSelected = -3;

    int getSelectedIndex() const noexcept { return selected; }
    void selectBlock (int index);   // as if clicked (inputSelected / outputSelected too)
    std::function<void (int)> onSelectionChanged;

    /** What the IN and OUT tiles show (the main window knows the routing). */
    void setJackTiles (const kit::UtilityTileInfo& in, const kit::UtilityTileInfo& out);

    /** 235 with split paths (two rows), else the usual pane height. */
    int getIdealHeight() const;
    std::function<void()> onHeightChanged;

    /** "Find plugins..." in the add menu (opens Settings > Plugins). */
    std::function<void()> onFindPlugins;

    /** Call from a UI timer: tile states (on/off, loaded file) can change anywhere. */
    void refresh();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    /** What a block shows as gear (shape, kind label, name, on). */
    static kit::BlockInfo describe (const Block&);

    /** What a plugin block's tile shows: format, name, maker, its state. */
    static kit::UtilityTileInfo describePlugin (const Block&);

    /** The Add block menu (the "+" tile, Insert before / after): block
        types, then Plugin ▸ makers ▸ plugins, Find plugins... */
    juce::PopupMenu blockTypeMenu (int insertAt, int lane = 0);

    /** The types the Add block menu offers: getMenuBlockTypes() (hidden units left out). Tests
        set getBlockTypes() to reach a unit still hidden (the Gate pair before the rig test). */
    std::function<std::vector<BlockType>()> menuBlockTypes = [] { return getMenuBlockTypes(); };

    /** The Add block menu's block types (U1, fx-g7-README §9): AMP & CAB,
        today's effects as plain items, then FX UNITS by family with the
        model name on the right. `types` is getMenuBlockTypes() in the app
        (hidden ones left out); tests pass all of them. Message thread. */
    static void addBlockTypes (juce::PopupMenu&, const std::vector<BlockType>& types,
                               std::function<void (const juce::String&)> onPick);

    /** The Gate pair entry (U2, GATE-PLAN decision 21): "Gate pair (before +
        after amp)…" after the units of Dynamics, while the Pedal Gate is
        offered. Enabled only with an amp in the patch. */
    struct GatePair
    {
        bool enabled = false;
        std::function<void()> onPick;
    };

    static void addBlockTypes (juce::PopupMenu&, const std::vector<BlockType>& types,
                               std::function<void (const juce::String&)> onPick, const GatePair& gatePair);

    static juce::String gatePairText();   // "Gate pair (before + after amp)…"

    static constexpr int addMenuMinWidth = 220;   // fx-add-block-menu: room for the model names
    juce::Rectangle<int> getAddTileBounds() const noexcept { return addTile; }

private:
    /** A block's tile: gear (a placeholder) or a utility tile (a plugin). */
    struct TileView
    {
        std::unique_ptr<kit::GearPlaceholder> gear;
        std::unique_ptr<kit::UtilityTile> utility;
        std::unique_ptr<kit::PedalEqFace> g7;   // the G7: its still face at 0.4 over the (hidden) placeholder
        std::unique_ptr<kit::PedalGateFace> s2; // the S2: likewise (fx-s2-tile-*)
        std::unique_ptr<StudioGateTile> x4;     // the X4: its rack tile with the live mini history (fx-x4-tile-*)

        juce::Component& component() const { return gear != nullptr ? static_cast<juce::Component&> (*gear) : *utility; }
    };

    void rebuildTiles();
    void updateTile (TileView&, const Block&);
    juce::Rectangle<int> getBoardBounds() const;

    void select (int index);
    void showBlockMenu (int index);
    void showAddMenu (int insertAt);
    void showPathMenu (int lane);

    /** Where block i sits: 0 = the main line, 1 = path A, 2 = path B. */
    int rowOf (int index) const;
    juce::Rectangle<int> selectedBounds() const;

    ShowSession& session;
    Chain* chain = nullptr;
    int selected = 0;
    std::vector<juce::Rectangle<int>> tiles;
    std::vector<TileView> views;
    juce::Rectangle<int> addTile;
    kit::UtilityTile inTile, outTile;
    juce::Rectangle<int> pathRows[2];   // A, B (empty without a split)
    bool hadSplit = false;
    juce::Path addTileOutline;
    juce::String lastState;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChainStrip)
};

} // namespace encore
