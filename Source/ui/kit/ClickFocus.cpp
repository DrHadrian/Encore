// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/ClickFocus.h"

namespace encore::kit::clickFocus
{

namespace
{
    constexpr auto property = "encoreClickFocus";

    struct Watcher;
    Watcher* current = nullptr;   // made on the first take(), freed at JUCE's shutdown

    /** Watches every click while a control holds the keys; one, for the app's life. */
    struct Watcher final : public juce::MouseListener,
                           private juce::DeletedAtShutdown
    {
        Watcher() { juce::Desktop::getInstance().addGlobalMouseListener (this); }

        ~Watcher() override
        {
            juce::Desktop::getInstance().removeGlobalMouseListener (this);
            current = nullptr;
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            // A click anywhere but on the holder (another control, a popup, another
            // window) hands the keys back.
            if (auto* c = held.getComponent(); c != nullptr && e.eventComponent != c && ! c->isParentOf (e.eventComponent))
                release (*c);
        }

        juce::Component::SafePointer<juce::Component> held;
    };

    Watcher& getWatcher()
    {
        if (current == nullptr)
            current = new Watcher();   // DeletedAtShutdown frees it

        return *current;
    }

    /** The nearest ancestor that wants the keys: the main window, the show's. */
    juce::Component* showFor (juce::Component& c)
    {
        for (auto* p = c.getParentComponent(); p != nullptr; p = p->getParentComponent())
            if (p->getWantsKeyboardFocus())
                return p;

        return nullptr;
    }
}

void allow (juce::Component& c)
{
    // Never focusable by Tab or by JUCE handing focus back after a popup: only
    // take() makes it want the keys, for as long as it holds them.
    c.getProperties().set (property, true);
    c.setWantsKeyboardFocus (false);
    c.setMouseClickGrabsKeyboardFocus (false);
}

bool isAllowed (const juce::Component& c) noexcept
{
    return (bool) c.getProperties()[property];
}

void take (juce::Component& c)
{
    JUCE_ASSERT_MESSAGE_THREAD
    jassert (isAllowed (c));
    auto& w = getWatcher();

    if (auto* before = w.held.getComponent(); before != nullptr && before != &c)
        before->setWantsKeyboardFocus (false);

    w.held = &c;
    c.setWantsKeyboardFocus (true);
    c.grabKeyboardFocus();
}

void release (juce::Component& c)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (current != nullptr && current->held.getComponent() == &c)
        current->held = nullptr;

    // It can't take the keys again on its own (Tab, focus restored after a popup).
    c.setWantsKeyboardFocus (false);

    if (! c.hasKeyboardFocus (true))
        return;

    if (auto* show = showFor (c))
        show->grabKeyboardFocus();
    else
        c.giveAwayKeyboardFocus();
}

void releaseWhileGoing (juce::Component& c)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (current != nullptr && current->held.getComponent() == &c)
        current->held = nullptr;

    c.setWantsKeyboardFocus (false);

    if (! c.hasKeyboardFocus (true))
        return;

    // Its window may be going too (quitting): hand the keys back later, if the
    // show is still there and no one else has them by then.
    juce::Component::SafePointer<juce::Component> show (showFor (c));

    juce::MessageManager::callAsync ([show]
    {
        if (auto* s = show.getComponent(); s != nullptr && s->isShowing() && juce::Component::getCurrentlyFocusedComponent() == nullptr)
            s->grabKeyboardFocus();
    });
}

void arrived (juce::Component& c)
{
    // Focus that didn't come from take() (JUCE restoring it, say): not this
    // control's to keep. Hand it back after this focus change has finished.
    if (current != nullptr && current->held.getComponent() == &c)
        return;

    juce::Component::SafePointer<juce::Component> safe (&c);

    juce::MessageManager::callAsync ([safe]
    {
        if (auto* s = safe.getComponent(); s != nullptr && (current == nullptr || current->held.getComponent() != s))
            release (*s);
    });
}

juce::Component* holder() noexcept
{
    return current != nullptr ? current->held.getComponent() : nullptr;
}

} // namespace encore::kit::clickFocus
