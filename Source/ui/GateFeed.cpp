// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/GateFeed.h"

#include <map>

namespace encore
{

namespace
{
    /** The feeds by gate, and the 30 Hz timer that pumps them (runs only while
        a feed exists). Let go at JUCE's shutdown. */
    struct Feeds final : private juce::Timer, private juce::DeletedAtShutdown
    {
        ~Feeds() override
        {
            stopTimer();
            clearSingletonInstance();
        }

        void timerCallback() override
        {
            for (auto& [gate, feed] : feeds)
                feed->pump();
        }

        GateFeed& take (GateBlock& gate)
        {
            auto& slot = feeds[&gate];

            if (slot == nullptr)
                slot = std::make_unique<GateFeed> (gate);

            if (! isTimerRunning())
                startTimerHz (30);

            return *slot;
        }

        void drop (const GateBlock& gate)
        {
            feeds.erase (const_cast<GateBlock*> (&gate));

            if (feeds.empty())
                stopTimer();
        }

        std::map<GateBlock*, std::unique_ptr<GateFeed>> feeds;

        JUCE_DECLARE_SINGLETON_INLINE (Feeds, false)
    };
}

namespace
{
    int outlivedGates = 0;   // message thread
}

int GateFeed::numOutlivedGates() noexcept { return outlivedGates; }

GateFeed::GateFeed (GateBlock& gate) : block (gate), blockAlive (&gate), ring ((size_t) ringFrames)
{
    // Frames waiting from before (an earlier view) are old: start clean.
    Frame stale;

    while (block.popDisplayFrame (stale))
    {
    }
}

GateFeed::~GateFeed()
{
    if (blockAlive != nullptr)
        block.setDisplayActive (false);
    else
        ++outlivedGates;   // never touch a freed gate
}

const GateFeed::Frame& GateFeed::at (int fromOldest) const noexcept
{
    static const Frame silent;

    if (! juce::isPositiveAndBelow (fromOldest, count))
        return silent;

    return ring[(size_t) ((start + fromOldest) % ringFrames)];
}

void GateFeed::pump() noexcept
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (blockAlive == nullptr)
        return;   // its gate was freed: the view goes with the next chain swap

    Frame frame;
    bool any = false;

    while (block.popDisplayFrame (frame))
    {
        if (count < ringFrames)
            ring[(size_t) ((start + count++) % ringFrames)] = frame;
        else
        {
            ring[(size_t) start] = frame;
            start = (start + 1) % ringFrames;
        }

        any = true;
    }

    if (any)
        ++generation;
}

GateFeed::Viewer::Viewer (GateBlock& gate)
{
    JUCE_ASSERT_MESSAGE_THREAD

    shared = &Feeds::getInstance()->take (gate);

    if (shared->viewers++ == 0)
        gate.setDisplayActive (true);
}

GateFeed::Viewer::~Viewer()
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (--shared->viewers == 0)
        if (auto* feeds = Feeds::getInstanceWithoutCreating())
            feeds->drop (shared->block);   // its destructor stops the engine's pushes
}

void GateFeed::pumpAll()
{
    if (auto* feeds = Feeds::getInstanceWithoutCreating())
        for (auto& [gate, feed] : feeds->feeds)
            feed->pump();
}

int GateFeed::numFeeds()
{
    auto* feeds = Feeds::getInstanceWithoutCreating();
    return feeds != nullptr ? (int) feeds->feeds.size() : 0;
}

} // namespace encore
