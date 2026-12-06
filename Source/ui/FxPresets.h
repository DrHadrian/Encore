// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "session/PresetLibrary.h"
#include "ui/kit/DialogFrame.h"

namespace encore
{

class Block;
class ShowSession;

/** Every FX Unit's presets in Edit (fx-g7-README §5): the block header's
    "Preset: <name> ▾", its menu (FACTORY · YOUR PRESETS · IN THIS SHOW, then
    what can be done with the picked one) and the four dialogs (Save preset,
    Replace preset, Rename preset, Delete preset). The edits go through
    ShowSession (one call each); this computer's library through
    PresetLibrary. Message thread. */
namespace fxPresets
{
    /** "Mid push", "My lead", or "" (none picked). */
    juce::String pickedName (const ShowSession&, int blockIndex, const Block&);

    /** "Preset: Mid push", "Preset: Mid push (edited)", "Preset: —". */
    juce::String buttonText (const ShowSession&, int blockIndex, const Block&);

    /** What a menu item does. */
    enum class Action { pick, back, saveNew, saveChanges, keep, rename, remove };

    struct Item
    {
        Action action = Action::pick;
        juce::String presetRef;   // pick: "factory:<id>" / "user:<name>"; keep, rename, remove: the preset's name
    };

    /** The menu for the block's picked preset, and the item to highlight
        when it opens (0 = none): "Save changes to …" or "Save as new
        preset…" when the values differ from the preset. Items carry their
        Item through onItem. */
    juce::PopupMenu buildMenu (const ShowSession&, int blockIndex, const Block&, const PresetLibrary&,
                               std::function<void (Item)> onItem, int& highlightId);

    /** Where the preset menu and its dialogs act: the session, the block's
        index, this computer's library, and the block itself, looked up when
        an item runs (null: it went, e.g. with a patch rebuild, and nothing
        happens). afterEdit runs after each change. */
    struct Target
    {
        Target (ShowSession& s, int index, PresetLibrary& lib, std::function<Block*()> blockFn, std::function<void()> after)
            : session (s), blockIndex (index), library (lib), block (std::move (blockFn)), afterEdit (std::move (after)) {}

        ShowSession& session;
        int blockIndex;
        PresetLibrary& library;
        std::function<Block*()> block;
        std::function<void()> afterEdit;

        /** The patch and block the menu opened on (set by showMenu, or by run
            when empty). Every action, and every dialog's answer, checks they
            are still the active patch and the block at blockIndex, and does
            nothing if not (a patch change by MIDI or a footswitch while a
            dialog is open). */
        juce::String patchKey, blockId;

        void remember();
        bool isStillThere() const;
    };

    /** Shows the preset menu under `button` (pressed while it's open), with
        the item to highlight, and runs what's picked (the header's Preset ▾
        and the inspector's Preset field). */
    void showMenu (juce::Component& button, Target target);

    /** Runs one item: picks and saves at once; Save as new, Rename and Delete
        through their dialogs over `from`'s window. A name in use is any user
        preset of this unit (on this computer or in this show) or a factory
        preset's name: Save under a preset's asks to replace it first; a
        factory name is refused in both dialogs. */
    void run (juce::Component& from, const Target& target, Item item);

    /** The name Save preset proposes: the picked user preset's own name, a
        factory preset's name plus a number ("Mid push 2"), or "". */
    juce::String proposedName (const ShowSession&, int blockIndex, const Block&, const PresetLibrary&);

    /** A dialog over the window (kit DialogFrame, 440 wide): Save preset and
        Rename preset have a Name field; Replace and Delete ask. Enter = the
        primary button, Esc = Cancel. The owner adds getOverlay() to the top-
        level component, fills it and enters its modal state; `done` is called
        once with the name typed (empty for Cancel) and then the owner lets
        go of it. */
    class Dialog final
    {
    public:
        enum class Kind { save, rename, replace, remove };

        /** What a typed name is already: nothing, a preset of the user's (on
            this computer or in this show), or a factory preset's name. */
        enum class NameUse { free, preset, factory };

        /** `nameUse`: for Save and Rename (null: every name is free). A name
            in use says so in amber, live, and the button stays off: always
            for a factory name; for a preset's, in Rename (Save then asks to
            replace it). */
        Dialog (Kind, const juce::String& unitName, const juce::String& presetName,
                std::function<NameUse (const juce::String&)> nameUse, std::function<void (juce::String)> done);
        ~Dialog();

        juce::Component& getOverlay() noexcept { return *overlay; }
        kit::DialogFrame& getFrame() noexcept { return frame; }
        juce::TextEditor* getNameField() noexcept;

        /** The primary button (Save, Rename, Replace, Delete). */
        juce::TextButton& getPrimary() noexcept { return *primary; }

        void confirm();
        void cancel();

        static constexpr int width = 440;

        /** How many dialogs exist (tests: one left behind is a leak). */
        static int countForTests() noexcept;

    private:
        class Body;
        friend void show (juce::Component&, std::unique_ptr<Dialog>);

        void finish (juce::String answer);

        Kind kind;
        kit::DialogFrame frame;
        std::unique_ptr<Body> body;
        juce::TextButton* primary = nullptr;
        std::unique_ptr<kit::DialogOverlay> overlay;
        std::function<void (juce::String)> onDone;
        bool finished = false;
        bool ownsItself = false;

        // Shown by show(): it goes with the window if the app quits while it's open.
        struct TopWatch;
        std::unique_ptr<TopWatch> topWatch;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    };

    /** Shows a dialog over the top-level component of `from`; the overlay
        is owned until `done` has run. */
    void show (juce::Component& from, std::unique_ptr<Dialog> dialog);
}

} // namespace encore
