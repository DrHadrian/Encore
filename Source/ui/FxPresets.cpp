// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/FxPresets.h"

#include "engine/core/Block.h"
#include "engine/core/FactoryPresets.h"
#include "session/PatchBuilder.h"
#include "session/ShowSession.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreLookAndFeel.h"
#include "ui/theme/EncoreTheme.h"
#include "ui/theme/Paint.h"

namespace encore::fxPresets
{

using namespace theme;

namespace
{
    const juce::String factoryPrefix ("factory:"), userPrefix ("user:");

    juce::String quoted (const juce::String& name)
    {
        return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9c")) + name + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9d"));
    }

    juce::String ellipsis (const juce::String& text)
    {
        return text + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
    }

    bool libraryHas (const PresetLibrary& library, const juce::String& type, const juce::String& name)
    {
        return library.exists (type, name);
    }

    // Body layout (targets fx-g7-save-preset ...: frame 440 wide, content 100 high).
    constexpr int padTop = 16, fieldX = 80, fieldH = 24, labelW = 52, gap = 8, errorRoom = 4, helpLineH = 18, padBottom = 16;
}

juce::String pickedName (const ShowSession& session, int blockIndex, const Block& block)
{
    const auto ref = session.getBlockPreset (blockIndex);

    if (ref.startsWith (factoryPrefix))
    {
        if (const auto* preset = presets::find (block, ref.substring (factoryPrefix.length())))
            return preset->name;

        return {};
    }

    return ref.startsWith (userPrefix) ? ref.substring (userPrefix.length()) : juce::String();
}

juce::String buttonText (const ShowSession& session, int blockIndex, const Block& block)
{
    const auto name = pickedName (session, blockIndex, block);

    if (name.isEmpty())
        return "Preset: " + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94"));   // "Preset: —"

    return "Preset: " + name + (session.isPresetEdited (blockIndex) ? " (edited)" : "");
}

juce::PopupMenu buildMenu (const ShowSession& session, int blockIndex, const Block& block, const PresetLibrary& library,
                           std::function<void (Item)> onItem, int& highlightId)
{
    highlightId = 0;
    juce::PopupMenu menu;
    int nextId = 1;
    const auto type = block.getTypeId();
    const auto picked = session.getBlockPreset (blockIndex);
    const auto edited = session.isPresetEdited (blockIndex);

    auto add = [&] (const juce::String& text, Item item, bool ticked = false, bool enabled = true)
    {
        const auto id = nextId++;
        juce::PopupMenu::Item i (text);
        i.itemID = id;
        i.isTicked = ticked;
        i.isEnabled = enabled;
        i.action = [onItem, item] { if (onItem != nullptr) onItem (item); };
        menu.addItem (std::move (i));
        return id;
    };

    // FACTORY: the code's names.
    menu.addSectionHeader ("Factory");

    for (const auto& p : block.getFactoryPresets())
        add (p.name, { Action::pick, factoryPrefix + p.id }, picked == factoryPrefix + juce::String (p.id));

    // YOUR PRESETS: this computer's, A-Z.
    menu.addSectionHeader ("Your presets");
    const auto mine = library.loadAll (type);

    if (mine.empty())
        add ("No presets saved yet", {}, false, false);

    for (const auto& p : mine)
        add (p.name, { Action::pick, userPrefix + p.name }, picked.equalsIgnoreCase (userPrefix + p.name));

    // IN THIS SHOW: only the ones this computer doesn't have.
    juce::StringArray showOnly;

    for (const auto& [name, values] : session.getShowPresets (type))
        if (! libraryHas (library, type, name))
            showOnly.add (name);

    if (! showOnly.isEmpty())
    {
        menu.addSectionHeader ("In this show");

        for (const auto& name : showOnly)
            add (name, { Action::pick, userPrefix + name }, picked == userPrefix + name);
    }

    // What can be done with the picked one (README §5's table).
    menu.addSeparator();
    const auto name = pickedName (session, blockIndex, block);
    const auto isUser = picked.startsWith (userPrefix);
    const auto onComputer = isUser && libraryHas (library, type, name);

    if (onComputer && edited)
        highlightId = add ("Save changes to " + quoted (name), { Action::saveChanges, {} });

    const auto saveNew = add (ellipsis ("Save as new preset"), { Action::saveNew, {} });

    if (edited && ! onComputer)
        highlightId = saveNew;

    if (edited && picked.isNotEmpty())
        add ("Back to " + quoted (name), { Action::back, {} });

    if (isUser && ! onComputer)
        add ("Keep " + quoted (name) + " on this computer", { Action::keep, name });

    if (onComputer)
    {
        menu.addSeparator();
        add (ellipsis ("Rename " + quoted (name)), { Action::rename, name });
        add (ellipsis ("Delete " + quoted (name)), { Action::remove, name });
    }

    return menu;
}

namespace
{
    constexpr int menuWidth = 250;   // the preset menu (fx-g7-preset-menu)

    /** The unit's plain name for the dialogs' texts ("Pedal EQ"). */
    juce::String unitName (const Block& block)
    {
        for (const auto& t : getBlockTypes())
            if (t.id == block.getTypeId())
                return t.displayName;

        return block.getName();
    }
}

void Target::remember()
{
    patchKey = session.getActivePatchId();
    blockId = session.getBlockId (blockIndex);
}

bool Target::isStillThere() const
{
    return patchKey.isNotEmpty() && session.getActivePatchId() == patchKey && session.getBlockId (blockIndex) == blockId;
}

void showMenu (juce::Component& button, Target target)
{
    auto* block = target.block != nullptr ? target.block() : nullptr;

    if (block == nullptr)
        return;

    target.remember();   // the menu acts on this patch's block, or on nothing

    int highlight = 0;
    juce::Component::SafePointer<juce::Component> from (&button);
    auto shared = std::make_shared<Target> (std::move (target));

    auto menu = buildMenu (shared->session, shared->blockIndex, *block, shared->library,
                           [from, shared] (Item item)
                           {
                               if (from != nullptr)
                                   run (*from, *shared, item);
                           },
                           highlight);

    // The button looks pressed while its menu is open (fx-g7-README §1).
    if (auto* b = dynamic_cast<juce::Button*> (&button))
        b->setToggleState (true, juce::dontSendNotification);

    auto options = juce::PopupMenu::Options().withTargetComponent (&button)
                                             .withMinimumWidth (menuWidth)
                                             .withMaximumNumColumns (1);

    if (highlight != 0)
        options = options.withInitiallySelectedItem (highlight);

    menu.showMenuAsync (options, [from] (int)
    {
        if (auto* b = dynamic_cast<juce::Button*> (from.getComponent()))
            b->setToggleState (false, juce::dontSendNotification);

        // A field (the inspector's Preset) opens again only once it knows its menu went.
        if (auto* box = dynamic_cast<juce::ComboBox*> (from.getComponent()))
            box->hidePopup();
    });
}

void run (juce::Component& from, const Target& givenTarget, Item item)
{
    auto target = givenTarget;

    if (target.patchKey.isEmpty())
        target.remember();   // called straight (not from the menu): this patch, now

    auto* block = target.block != nullptr && target.isStillThere() ? target.block() : nullptr;

    if (block == nullptr)
        return;   // the patch changed (or the block went) since the menu opened

    using Kind = Dialog::Kind;
    auto& session = target.session;
    auto& library = target.library;
    const auto index = target.blockIndex;
    const auto type = block->getTypeId();
    const auto unit = unitName (*block);
    const auto picked = pickedName (session, index, *block);
    const auto afterEdit = target.afterEdit != nullptr ? target.afterEdit : [] {};
    auto* sessionPtr = &session;
    auto* libraryPtr = &library;
    const auto ref = item.presetRef;

    // A name in use: a factory preset's, or a user preset's on this computer or in this show.
    juce::StringArray factoryNames;

    for (const auto& p : block->getFactoryPresets())
        factoryNames.add (p.name);

    const auto nameUse = [sessionPtr, libraryPtr, type, factoryNames] (const juce::String& typed)
    {
        const auto name = typed.trim();

        if (factoryNames.contains (name, true))
            return Dialog::NameUse::factory;

        if (libraryPtr->exists (type, name))
            return Dialog::NameUse::preset;

        for (const auto& [shown, values] : sessionPtr->getShowPresets (type))
            if (shown.equalsIgnoreCase (name))
                return Dialog::NameUse::preset;

        return Dialog::NameUse::free;
    };

    switch (item.action)
    {
        case Action::pick:        session.pickPreset (index, ref, library);         afterEdit(); break;
        case Action::back:        session.backToPreset (index);                     afterEdit(); break;
        case Action::saveChanges: session.savePreset (index, picked, library);      afterEdit(); break;
        case Action::keep:        session.keepPresetOnComputer (type, ref, library); afterEdit(); break;

        case Action::saveNew:
        {
            juce::Component::SafePointer<juce::Component> safeFrom (&from);

            show (from, std::make_unique<Dialog> (
                Kind::save, unit, proposedName (session, index, *block, library), nameUse,
                [safeFrom, sessionPtr, libraryPtr, index, unit, nameUse, afterEdit, target] (juce::String name)
                {
                    if (name.isEmpty() || ! target.isStillThere())
                        return;   // cancelled, or the patch changed while the dialog was open

                    // A preset's name asks first: Replace "My lead"? (A factory name can't get here.)
                    if (nameUse (name) == Dialog::NameUse::preset)
                    {
                        if (safeFrom != nullptr)
                            show (*safeFrom, std::make_unique<Dialog> (
                                Kind::replace, unit, name, nullptr,
                                [sessionPtr, libraryPtr, index, name, afterEdit, target] (juce::String answer)
                                {
                                    if (answer.isNotEmpty() && target.isStillThere())
                                    {
                                        sessionPtr->savePreset (index, name, *libraryPtr);
                                        afterEdit();
                                    }
                                }));
                        return;
                    }

                    sessionPtr->savePreset (index, name, *libraryPtr);
                    afterEdit();
                }));
            break;
        }

        case Action::rename:
            show (from, std::make_unique<Dialog> (
                Kind::rename, unit, ref,
                nameUse,
                [sessionPtr, libraryPtr, type, ref, afterEdit] (juce::String name)
                {
                    if (name.isNotEmpty() && name != ref)
                    {
                        sessionPtr->renamePreset (type, ref, name, *libraryPtr);
                        afterEdit();
                    }
                }));
            break;

        case Action::remove:
            show (from, std::make_unique<Dialog> (
                Kind::remove, unit, ref, nullptr,
                [sessionPtr, libraryPtr, type, ref, afterEdit] (juce::String answer)
                {
                    if (answer.isNotEmpty())
                    {
                        sessionPtr->deletePreset (type, ref, *libraryPtr);
                        afterEdit();
                    }
                }));
            break;
    }
}

juce::String proposedName (const ShowSession& session, int blockIndex, const Block& block, const PresetLibrary& library)
{
    const auto picked = session.getBlockPreset (blockIndex);
    const auto name = pickedName (session, blockIndex, block);

    if (name.isEmpty())
        return {};

    if (picked.startsWith (userPrefix))
        return name;

    // A factory preset: its name and the first free number ("Mid push 2").
    const auto shown = session.getShowPresets (block.getTypeId());
    const auto inShow = [&shown] (const juce::String& candidate)
    {
        return std::any_of (shown.begin(), shown.end(), [&candidate] (const auto& p) { return p.first.equalsIgnoreCase (candidate); });
    };

    for (int n = 2; n < 1000; ++n)
        if (const auto candidate = name + " " + juce::String (n); ! library.exists (block.getTypeId(), candidate) && ! inShow (candidate))
            return candidate;

    return name;
}

//==============================================================================
class Dialog::Body final : public juce::Component
{
public:
    Body (Dialog& d, Kind k, const juce::String& unitName, const juce::String& presetName,
          std::function<Dialog::NameUse (const juce::String&)> nameUse)
        : dialog (d), kind (k), use (std::move (nameUse))
    {
        if (kind == Kind::save || kind == Kind::rename)
        {
            label.setText ("Name", juce::dontSendNotification);
            label.setFont (font (type::bodySmall));
            label.setColour (juce::Label::textColourId, paint::c (colour::textTertiary));
            addAndMakeVisible (label);

            field.setText (presetName, false);
            field.setInputRestrictions (PresetLibrary::maxNameLength);
            field.setSelectAllWhenFocused (true);
            field.onTextChange = [this] { update(); };
            field.onReturnKey = [this] { dialog.confirm(); };
            field.onEscapeKey = [this] { dialog.cancel(); };
            field.setTitle ("Name");
            addAndMakeVisible (field);

            help = kind == Kind::save ? "Saved on this computer for every " + unitName + ", and kept in this show while a patch uses it."
                                      : juce::String ("Renames it on this computer and in this show's patches that use it.");
        }
        else
        {
            question = kind == Kind::replace ? "Replace " + quoted (presetName) + "?"
                                             : "Delete " + quoted (presetName) + " from this computer?";
            // One copy per show (Adrian, 5 Dec, after the U1 audit): the show follows the latest save.
            help = kind == Kind::replace ? juce::String ("This show keeps one copy: its other patches that use it keep their sound and show (edited) until you pick it again.")
                                         : juce::String ("Patches that use it keep their sound and its copy in the show.");
            setWantsKeyboardFocus (true);
        }

        original = presetName;
    }

    int idealHeight() const
    {
        const auto helpLines = 2;

        if (kind == Kind::save || kind == Kind::rename)
            return padTop + fieldH + (kind == Kind::rename ? errorRoom : 0) + gap + helpLines * helpLineH + padBottom;   // Rename keeps room for its error

        return padTop + helpLineH + gap + helpLines * helpLineH + padBottom;
    }

    juce::String getName() const { return field.getText().trim(); }

    /** An empty name keeps the button off; so does a name in use, live: a
        factory one in both dialogs, a preset's in Rename (Save asks to
        replace it after). */
    bool canConfirm() const
    {
        if (kind == Kind::replace || kind == Kind::remove)
            return true;

        return getName().isNotEmpty() && errorText().isEmpty();
    }

    juce::String errorText() const
    {
        if ((kind != Kind::save && kind != Kind::rename) || use == nullptr || getName().isEmpty())
            return {};

        if (kind == Kind::rename && getName().equalsIgnoreCase (original))
            return {};

        switch (use (getName()))
        {
            case Dialog::NameUse::factory: return "A factory preset has this name";
            case Dialog::NameUse::preset:  return kind == Kind::rename ? juce::String ("A preset with this name already exists") : juce::String();
            case Dialog::NameUse::free:    break;
        }

        return {};
    }

    bool showsError() const { return errorText().isNotEmpty(); }

    void update()
    {
        if (dialog.primary != nullptr)
            dialog.primary->setEnabled (canConfirm());

        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (size::dialogPadX, 0).withTrimmedTop (padTop);

        if (kind == Kind::save || kind == Kind::rename)
        {
            auto row = r.removeFromTop (fieldH);
            label.setBounds (row.removeFromLeft (labelW));
            field.setBounds (row.withX (fieldX).withRight (getWidth() - size::dialogPadX));
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (size::dialogPadX, 0).withTrimmedTop (padTop).toFloat();

        if (kind == Kind::save || kind == Kind::rename)
        {
            r.removeFromTop ((float) fieldH);

            // Rename's error sits in the gap under the field (room kept for it);
            // Save's (a factory name) stands in for the help, which has none.
            const auto under = r.removeFromTop ((float) (gap + (kind == Kind::rename ? errorRoom : 0)));

            if (showsError() && kind == Kind::rename)
                paint::text (g, errorText(), under.withX ((float) fieldX - 1.0f).withRight (r.getRight()), type::caption, colour::amber);

            if (showsError() && kind == Kind::save)
            {
                paint::text (g, errorText() + ": pick another name.", r.removeFromTop ((float) helpLineH), type::bodySmall, colour::amber);
                return;
            }
        }
        else
        {
            paint::text (g, question, r.removeFromTop ((float) helpLineH), type::noticeText, colour::text);
            r.removeFromTop ((float) gap);
        }

        g.setFont (font (type::bodySmall));
        g.setColour (paint::c (colour::textSecondary));
        g.drawFittedText (help, r.removeFromTop ((float) (2 * helpLineH)).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.isKeyCode (juce::KeyPress::returnKey)) { dialog.confirm(); return true; }
        if (key.isKeyCode (juce::KeyPress::escapeKey)) { dialog.cancel(); return true; }
        return false;
    }

    juce::TextEditor field;

private:
    Dialog& dialog;
    const Kind kind;
    std::function<Dialog::NameUse (const juce::String&)> use;
    juce::Label label;
    juce::String help, question, original;
};

namespace { int liveDialogs = 0; }   // message thread only

int Dialog::countForTests() noexcept { return liveDialogs; }

Dialog::Dialog (Kind k, const juce::String& unitName, const juce::String& presetName,
                std::function<NameUse (const juce::String&)> nameUse, std::function<void (juce::String)> done)
    : kind (k),
      frame (k == Kind::save ? "Save preset" : k == Kind::rename ? "Rename preset" : k == Kind::replace ? "Replace preset" : "Delete preset",
             k == Kind::save ? "Close: don't save" : "Close: change nothing"),
      onDone (std::move (done))
{
    ++liveDialogs;
    body = std::make_unique<Body> (*this, k, unitName, presetName, std::move (nameUse));
    frame.setContent (body.get());
    frame.addFooterButton ("Cancel").onClick = [this] { cancel(); };

    const auto primaryText = k == Kind::save ? "Save" : k == Kind::rename ? "Rename" : k == Kind::replace ? "Replace" : "Delete";
    primary = &frame.addFooterButton (primaryText, k == Kind::replace || k == Kind::remove ? Variant::danger : Variant::primary);
    primary->onClick = [this] { confirm(); };
    frame.onClose = [this] { cancel(); };

    // Title, the body, the footer (with its line), and the border.
    const auto h = 1 + size::dialogTitleBar + body->idealHeight() + 1 + size::dialogFooter + 1;
    frame.setCloseButtonShown (false);   // Cancel is in the footer (targets: no ✕)
    overlay = std::make_unique<kit::DialogOverlay> (frame, juce::Rectangle<int> (width + 2, h));   // h has the borders
    overlay->setTopFor (220);   // top 340 in 900, whatever the height (fx-g7-save-preset, -rename-taken)
    body->update();
}

// Deletes a dialog that owns itself when the window it sits on goes (the app
// quit with it open): no answer, nothing done.
struct Dialog::TopWatch final : private juce::ComponentListener
{
    TopWatch (Dialog& d, juce::Component& t) : dialog (d), top (&t) { t.addComponentListener (this); }
    ~TopWatch() override
    {
        if (top != nullptr)
            top->removeComponentListener (this);
    }

    void componentBeingDeleted (juce::Component& c) override
    {
        c.removeComponentListener (this);
        top = nullptr;
        delete &dialog;   // and this watch with it
    }

    Dialog& dialog;
    juce::Component* top;
};

Dialog::~Dialog()
{
    --liveDialogs;
    *alive = false;   // an answer's pending delete finds it gone
    topWatch.reset();

    if (overlay != nullptr && overlay->isCurrentlyModal (false))
        overlay->exitModalState (0);
}

void Dialog::finish (juce::String answer)
{
    finished = true;

    if (onDone != nullptr)
        onDone (answer);

    // Shown by show(): it goes, with its overlay, after this click.
    if (ownsItself)
        juce::MessageManager::callAsync ([this, stillHere = std::weak_ptr<bool> (alive)]
        {
            if (const auto flag = stillHere.lock(); flag != nullptr && *flag)
                delete this;   // the destructor ends the overlay's modal state
        });
}

juce::TextEditor* Dialog::getNameField() noexcept
{
    return kind == Kind::save || kind == Kind::rename ? &body->field : nullptr;
}

void Dialog::confirm()
{
    if (finished || ! body->canConfirm())
        return;

    finish (kind == Kind::save || kind == Kind::rename ? body->getName() : juce::String ("yes"));
}

void Dialog::cancel()
{
    if (! finished)
        finish ({});
}

//==============================================================================
void show (juce::Component& from, std::unique_ptr<Dialog> dialog)
{
    auto* top = from.getTopLevelComponent();

    if (top == nullptr || dialog == nullptr)
        return;

    // The dialog lives until it has answered; then it deletes itself and its overlay, after the click.
    auto* raw = dialog.release();
    raw->ownsItself = true;
    raw->topWatch = std::make_unique<Dialog::TopWatch> (*raw, *top);
    auto& overlay = raw->getOverlay();
    top->addAndMakeVisible (overlay);
    overlay.setBounds (top->getLocalBounds());
    overlay.enterModalState (true);

    if (auto* field = raw->getNameField())
        field->grabKeyboardFocus();
    else
        raw->body->grabKeyboardFocus();   // Enter = the primary button, Esc = Cancel
}

} // namespace encore::fxPresets
