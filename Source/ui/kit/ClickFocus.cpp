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
        Watcher()  { juce::Desktop::getInstance().addGlobalMouseListener (this); }

        ~Watcher() override
        {
            juce::Desktop::getInstance().removeGlobalMouseListener (this);
            current = nullptr;
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            // A click anywhere but on the holder hands the keys back.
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
}

void allow (juce::Component& c)
{
    c.getProperties().set (property, true);
    c.setWantsKeyboardFocus (true);
    c.setMouseClickGrabsKeyboardFocus (false);   // take() does it, deliberately
}

bool isAllowed (const juce::Component& c) noexcept
{
    return (bool) c.getProperties()[property];
}

void take (juce::Component& c)
{
    JUCE_ASSERT_MESSAGE_THREAD
    getWatcher().held = &c;
    c.grabKeyboardFocus();
}

void release (juce::Component& c)
{
    JUCE_ASSERT_MESSAGE_THREAD
    auto& w = getWatcher();

    if (w.held.getComponent() == &c)
        w.held = nullptr;

    if (! c.hasKeyboardFocus (true))
        return;

    // Back to the nearest ancestor that wants the keys (the main window: the show's).
    for (auto* p = c.getParentComponent(); p != nullptr; p = p->getParentComponent())
        if (p->getWantsKeyboardFocus())
        {
            p->grabKeyboardFocus();
            return;
        }

    c.giveAwayKeyboardFocus();
}

juce::Component* holder() noexcept
{
    return current != nullptr ? current->held.getComponent() : nullptr;
}

} // namespace encore::kit::clickFocus
