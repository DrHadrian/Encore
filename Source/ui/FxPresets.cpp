// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/FxPresets.h"

#include "engine/core/Block.h"
#include "engine/core/FactoryPresets.h"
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
        highlightId = add ("Save changes to " + quoted (name), { Action::saveChanges });

    const auto saveNew = add (ellipsis ("Save as new preset"), { Action::saveNew });

    if (edited && ! onComputer)
        highlightId = saveNew;

    if (edited && picked.isNotEmpty())
        add ("Back to " + quoted (name), { Action::back });

    if (isUser && ! onComputer)
        add ("Keep " + quoted (name) + " on this computer", { Action::keep });

    if (onComputer)
    {
        menu.addSeparator();
        add (ellipsis ("Rename " + quoted (name)), { Action::rename });
        add (ellipsis ("Delete " + quoted (name)), { Action::remove });
    }

    return menu;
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
    for (int n = 2; n < 1000; ++n)
        if (const auto candidate = name + " " + juce::String (n); ! library.exists (block.getTypeId(), candidate))
            return candidate;

    return name;
}

//==============================================================================
class Dialog::Body final : public juce::Component
{
public:
    Body (Dialog& d, Kind k, const juce::String& unitName, const juce::String& presetName, std::function<bool (const juce::String&)> isTaken)
        : dialog (d), kind (k), taken (std::move (isTaken))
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
            help = kind == Kind::replace ? juce::String ("Patches that use it keep their own copy until you pick it again.")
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

    /** An empty name keeps Save off; Rename also with a taken one (Save asks to replace after). */
    bool canConfirm() const
    {
        if (kind == Kind::replace || kind == Kind::remove)
            return true;

        return getName().isNotEmpty() && ! (kind == Kind::rename && showsError());
    }

    bool showsError() const
    {
        return kind == Kind::rename && taken != nullptr && getName().isNotEmpty()
            && ! getName().equalsIgnoreCase (original) && taken (getName());
    }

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

            // The error sits in the gap under the field (Rename only).
            const auto under = r.removeFromTop ((float) (gap + (kind == Kind::rename ? errorRoom : 0)));

            if (showsError())
                paint::text (g, "A preset with this name already exists", under.withX ((float) fieldX - 1.0f).withRight (r.getRight()),
                             type::caption, colour::amber);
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
    std::function<bool (const juce::String&)> taken;
    juce::Label label;
    juce::String help, question, original;
};

Dialog::Dialog (Kind k, const juce::String& unitName, const juce::String& presetName,
                std::function<bool (const juce::String&)> taken, std::function<void (juce::String)> done)
    : kind (k),
      frame (k == Kind::save ? "Save preset" : k == Kind::rename ? "Rename preset" : k == Kind::replace ? "Replace preset" : "Delete preset",
             k == Kind::save ? "Close: don't save" : "Close: change nothing"),
      onDone (std::move (done))
{
    body = std::make_unique<Body> (*this, k, unitName, presetName, std::move (taken));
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

Dialog::~Dialog() = default;

void Dialog::finish (juce::String answer)
{
    finished = true;

    if (onDone != nullptr)
        onDone (answer);

    // Shown by show(): it goes, with its overlay, after this click.
    if (ownsItself)
        juce::MessageManager::callAsync ([this]
        {
            overlay->exitModalState (0);
            delete this;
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
