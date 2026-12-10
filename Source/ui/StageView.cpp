// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/StageView.h"

#include <limits>
#include <optional>

#include "engine/blocks/PedalEqBlock.h"
#include "engine/blocks/GateBlock.h"
#include "ui/ChainStrip.h"
#include "ui/PedalEqCurveData.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/kit/DropBox.h"
#include "ui/kit/GearPlaceholder.h"
#include "ui/kit/MuteButton.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreLookAndFeel.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Paint.h"

namespace encore
{

using namespace theme;

namespace
{
    /** A G7 alone on its stomp (fx-g7-stomp-on/-off, board G7Parts): the stomp
        widget 25 px taller with the 92-wide mini curve under ON / OFF; the
        label and the footswitch move down with it. */
    namespace g7Stomp
    {
        constexpr int tileH = 172, wellTop = 66, wellH = 25, labelTop = 96, footTop = 122;
        constexpr int insetX = 7, insetY = 4, curvePoints = 78;   // the response across 78 px of the 92

        /** The height the footswitch is centred in (the board's 36 under a mini curve). */
        constexpr int footRoom (bool mini) { return mini ? 36 : size::stompFootH; }
    }

    /** A gate alone on its stomp (fx-gate-stomps, GateParts): the tile as tall as the G7's, an
        OPEN line under ON (an 8 px LED, amber and lit while the gate is open, and the word). */
    namespace gateStomp
    {
        constexpr int tileH = 172, openTop = 66, openH = 14, labelTop = 85, footTop = 116, foot = 42, led = 8, ledGap = 5;   // the foot round (42)
        constexpr juce::uint32 openInk = 0xffFFC46B, closedInk = 0xff6E6E75, ledOpen = 0xffFFB340, ledClosed = 0xff3A3022;
        constexpr theme::type::Style openStyle { 11.0f, theme::type::Weight::bold, 0.08f, true };
    }
}

namespace
{
    constexpr juce::uint32 unlockHoldMs = 1000;    // hold the lock this long to unlock
    constexpr juce::uint32 armedCueMs = 2000;      // a set-list tap stays armed this long (audit S2)
    constexpr juce::uint32 tunerHoldMs = 500;      // hold Tuner this long to open it (audit S3: a brush can't mute the show)
    constexpr int handleSize = 14;                 // layout editor: resize grip, px
    constexpr float warningCpu = 0.8f;             // the health widget warns above this load

    const juce::String& middot()
    {
        static const juce::String s (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        return s;
    }


    void noFocus (juce::Component& c)
    {
        c.setWantsKeyboardFocus (false);
        c.setMouseClickGrabsKeyboardFocus (false);
    }

    juce::String cueTitle (const RunItem& cue)
    {
        return cue.number.isNotEmpty() ? cue.number + "  " + cue.name : cue.name;
    }

    juce::String patchNameFor (const ShowModel& show, const RunItem& cue)
    {
        if (cue.uniquePatch)
            return cue.uniquePatch->name;

        if (const auto* patch = show.findPatch (cue.patchId))
            return patch->name;

        return "(patch missing)";
    }

    /** A widget's rectangle in the grid: cells (W + gap) / 24 wide, the gap
        between neighbours (SCREENS.md §3.3). */
    juce::Rectangle<int> gridCell (juce::Rectangle<int> grid, const StageWidget& w, int gapPx)
    {
        const auto gap = (float) gapPx;
        const auto cw = ((float) grid.getWidth() + gap) / (float) stageGridColumns;
        const auto ch = ((float) grid.getHeight() + gap) / (float) stageGridRows;
        const auto left = juce::roundToInt ((float) grid.getX() + (float) w.x * cw);
        const auto top = juce::roundToInt ((float) grid.getY() + (float) w.y * ch);
        const auto right = juce::roundToInt ((float) grid.getX() + (float) (w.x + w.width) * cw - gap);
        const auto bottom = juce::roundToInt ((float) grid.getY() + (float) (w.y + w.height) * ch - gap);
        return { left, top, juce::jmax (0, right - left), juce::jmax (0, bottom - top) };
    }

    float lineOf (const juce::Font& f)          { return f.getAscent() + f.getDescent(); }

    /** A new widget of a type at a cell: 4 × 2 cells, however it's added
        (dropped from the list, clicked in it or picked from the add menu). */
    StageWidget newWidget (StageWidgetType type, juce::Point<int> cell)
    {
        StageWidget w;
        w.type = type;
        w.x = cell.x;
        w.y = cell.y;
        w.width = size::newWidgetW;
        w.height = size::newWidgetH;

        if (type == StageWidgetType::text)
            w.text = "Text";

        return w;
    }

    /** The baseline of a line of text in a box of `lineHeight` starting at
        `top` (as CSS places it). */
    float baselineIn (const juce::Font& f, float top, float lineHeight)
    {
        return top + (lineHeight - lineOf (f)) * 0.5f + f.getAscent();
    }

    /** Cuts text to fit `width` with an ellipsis (list rows only). */
    juce::String ellipsized (const juce::Font& f, const juce::String& text, float width)
    {
        if (width <= 0.0f)
            return {};

        if (textWidth (f, text) <= width)
            return text;

        const auto dots = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
        auto cut = text;

        while (cut.isNotEmpty() && textWidth (f, cut.trimEnd() + dots) > width)
            cut = cut.dropLastCharacters (1);

        return cut.isEmpty() ? juce::String() : cut.trimEnd() + dots;
    }

    /** Words wrapped to `width` (explicit line breaks kept). */
    juce::StringArray wrapped (const juce::Font& f, const juce::String& text, float width)
    {
        juce::StringArray lines;

        for (const auto& paragraph : juce::StringArray::fromLines (text))
        {
            juce::String line;

            for (const auto& word : juce::StringArray::fromTokens (paragraph, " ", {}))
            {
                const auto candidate = line.isEmpty() ? word : line + " " + word;

                if (line.isNotEmpty() && textWidth (f, candidate) > width)
                {
                    lines.add (line);
                    line = word;
                }
                else
                {
                    line = candidate;
                }
            }

            lines.add (line);
        }

        return lines;
    }
}

//==============================================================================
/** A line of plain text in the toolbar ("Layout “Default”", the edit hint). */
class StageView::Caption final : public juce::Component
{
public:
    explicit Caption (const type::Style& s) : style (s) { setInterceptsMouseClicks (false, false); }

    void setText (const juce::String& newText)
    {
        if (newText != text)
        {
            text = newText;
            width = textWidth (font (style), text);
            repaint();
        }
    }

    int getIdealWidth() const noexcept { return (int) std::ceil (width) + 1; }

    void paint (juce::Graphics& g) override
    {
        paint::text (g, text, getLocalBounds().toFloat(), style, colour::textMuted);
    }

private:
    const type::Style& style;
    juce::String text;
    float width = 0.0f;
};

//==============================================================================
/** CPU with a 4 px bar and the dropout count, in the toolbar (§3.1). */
class StageView::MiniMeters final : public juce::Component
{
public:
    MiniMeters() { setInterceptsMouseClicks (false, false); }

    void setValues (int cpuPercent, int dropouts)
    {
        if (cpuPercent != cpu || dropouts != drops)
        {
            cpu = cpuPercent;
            drops = dropouts;
            cpuText = juce::String (cpu) + "%";
            dropsText = juce::String (drops);
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto lineH = lineOf (font (type::miniMeterLabel));
        const auto blockH = lineH * 2.0f + (float) (size::miniMeterBarH + 2 * size::miniMeterGap);
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), blockH);

        auto top = r.removeFromTop (lineH);
        paint::text (g, cpuLabel, top, type::miniMeterLabel, colour::textMuted);
        paint::text (g, cpuText, top, type::miniMeterLabel, colour::textMuted, juce::Justification::centredRight);
        r.removeFromTop ((float) size::miniMeterGap);

        const auto bar = r.removeFromTop ((float) size::miniMeterBarH);
        const auto radius = (float) size::miniMeterBarH * 0.5f;
        g.setColour (paint::c (colour::meterTrack));
        g.fillRoundedRectangle (bar, radius);
        g.setColour (paint::c ((float) cpu > warningCpu * 100.0f ? colour::amber : colour::healthy));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0, 100, cpu) / 100.0f), radius);
        r.removeFromTop ((float) size::miniMeterGap);

        paint::text (g, dropsLabel, r, type::miniMeterLabel, colour::textMuted);
        paint::text (g, dropsText, r, type::miniMeterLabel, colour::textMuted, juce::Justification::centredRight);
    }

private:
    const juce::String cpuLabel { "CPU" }, dropsLabel { "DROPOUTS" };
    juce::String cpuText { "0%" }, dropsText { "0" };
    int cpu = 0, drops = 0;
};

//==============================================================================
/** One widget (SCREENS.md §3.3, DESIGN-SYSTEM.md §5.11). update() gathers
    what it shows; only when that changed does it lay the content out again
    (texts, fitted fonts, bars) and repaint, so a still screen costs nothing
    and paint() only draws what was laid out. */
class StageView::Widget final : public juce::Component
{
public:
    Widget (StageView& o, const StageWidget& s) : spec (s), owner (o)
    {
        noFocus (*this);

        for (auto& levels : outputDb)
            levels.fill (-60.0f);

        if (spec.type == StageWidgetType::tuner)
        {
            tuner = std::make_unique<TunerDisplay>();
            tuner->setOverlay (false);
            tuner->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*tuner);
        }
    }

    StageWidget spec;
    bool held = false;   // an outlined Next / Panic button while pressed

    void update (const StageSnapshot& snapshot)
    {
        Content next;
        gather (snapshot, next);

        if (spec.type == StageWidgetType::tuner)
        {
            tuner->setReading (snapshot.tuner, owner.engine.getTunerMutes(), owner.engine.getTuner().getReferencePitch());
            tuner->setAlpha (owner.engine.isTunerOpen() ? 1.0f : state::disabledAlpha);
        }

        // Lay out and repaint only when something visible changed.
        if (! (next == content))
        {
            content = std::move (next);
            layOut();
            repaint();
        }
    }

    void resized() override
    {
        // The set list's window depends on the size: gather again.
        Content next;
        gather (owner.last, next);
        content = std::move (next);
        layOut();
    }

    void paint (juce::Graphics& g) override
    {
        paintFrame (g);

        for (auto& bar : bars)
        {
            g.setColour (paint::c (colour::widgetTrack));
            g.fillPath (bar.track);

            if (! bar.fill.isEmpty())
            {
                const juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (bar.track);

                if (bar.solid != 0)
                    g.setColour (paint::c (bar.solid).withMultipliedAlpha (bar.alpha));
                else
                    g.setGradientFill (bar.gradient);

                g.fillRect (bar.fill);
            }
        }

        for (auto& stomp : stompTiles)
        {
            const auto radius = (float) size::stompTileRadius * stomp.scale;
            const auto edge = stomp.on ? size::stompOnBorder : size::stompOffBorder;
            paint::verticalGradient (g, stomp.tile, stomp.on ? colour::stompOnTop : colour::stompOffTop,
                                     stomp.on ? colour::stompOnBot : colour::stompOffBot, radius);
            g.setColour (paint::c (stomp.on ? colour::stompOnEdge : colour::stompOffEdge));
            g.drawRoundedRectangle (stomp.tile.reduced (edge * 0.5f), radius, edge);
            g.setGradientFill (juce::ColourGradient::vertical (paint::c (colour::stompFootTop), stomp.foot.getY(),
                                                               paint::c (colour::stompFootBot), stomp.foot.getBottom()));
            g.fillEllipse (stomp.foot);
            g.setColour (paint::c (colour::stompFootEdge));
            g.drawEllipse (stomp.foot.reduced (0.5f), 1.0f);

            if (! stomp.curve.empty())
                paintMiniCurve (g, stomp);

            if (! stomp.led.isEmpty())
            {
                if (stomp.open)
                {
                    juce::Path dot;
                    dot.addEllipse (stomp.led);
                    juce::DropShadow (juce::Colour (gateStomp::ledOpen), juce::roundToInt (6.0f * stomp.scale), {}).drawForPath (g, dot);
                }

                g.setColour (juce::Colour (stomp.open ? gateStomp::ledOpen : gateStomp::ledClosed));
                g.fillEllipse (stomp.led);
            }
        }

        for (auto& row : rowFills)
        {
            g.setColour (paint::c (colour::selectedRow));
            g.fillRoundedRectangle (row, (float) size::rowRadius);
        }

        for (auto& row : armedRows)
        {
            g.setColour (paint::c (colour::armedRowFill));
            g.fillRoundedRectangle (row, (float) size::rowRadius);
            g.setColour (paint::c (colour::amber));
            g.drawRoundedRectangle (row.reduced (size::armedRowBorder * 0.5f), (float) size::rowRadius, size::armedRowBorder);
        }

        for (auto& mark : marks)
            drawIcon (g, mark.icon, mark.box, paint::c (mark.colour));

        for (auto& run : runs)
        {
            g.setColour (paint::c (inkAtRest (run.colour)));
            g.setFont (run.font);
            g.drawSingleLineText (run.text, juce::roundToInt (run.x), juce::roundToInt (run.baseline), run.justification);
        }

        paintTag (g);
    }

    /** "At rest" Outline (Next / Panic button) and not lit: dark, with a coloured outline. */
    bool isOutlinedAtRest() const noexcept
    {
        const auto canOutline = spec.type == StageWidgetType::nextButton || spec.type == StageWidgetType::panicButton;
        return canOutline && spec.outlineAtRest && ! held && content.state != State::active;   // pressed, it lights fully
    }

    /** Text colours at rest: Panic's words in its danger red and its sub line grey. */
    juce::uint32 inkAtRest (juce::uint32 ink) const noexcept
    {
        if (! isOutlinedAtRest() || spec.type != StageWidgetType::panicButton)
            return ink;

        if (ink == colour::textStrong) return colour::danger;
        if (ink == colour::panicSub)   return colour::textTertiary;
        return ink;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (spec.type == StageWidgetType::lockButton && owner.locked)
            owner.beginUnlockPress();

        if ((spec.type == StageWidgetType::nextButton || spec.type == StageWidgetType::panicButton) && ! e.mods.isPopupMenu() && spec.outlineAtRest)
        {
            held = true;   // an outlined button lights fully while pressed
            repaint();
        }

        // Panic always works, even locked: it's the emergency stop.
        if (spec.type == StageWidgetType::panicButton && ! e.mods.isPopupMenu())
        {
            owner.engine.panic();
            return;
        }

        if (owner.locked || e.mods.isPopupMenu())
            return;

        const auto type = spec.type;
        const auto at = e.position;

        if (type == StageWidgetType::nextButton)           owner.session.next();
        else if (type == StageWidgetType::previousButton)  owner.session.previous();
        else if (type == StageWidgetType::lockButton)      owner.setLocked (true);
        else if (type == StageWidgetType::tuner)
        {
            if (owner.engine.isTunerOpen())
                owner.engine.setTunerOpen (false);   // a tap closes it
            else
                owner.beginTunerHold();              // a hold opens it (audit S3)
        }
        else if (type == StageWidgetType::setList || type == StageWidgetType::stomps)
        {
            for (auto& [area, number] : hits)
            {
                if (! area.contains (at))
                    continue;

                if (type == StageWidgetType::setList)
                    owner.tapCue (number);   // a first tap arms it, a second goes (audit S2)
                else if (auto* chain = owner.engine.getChain())
                    chain->toggleStomp (number);

                break;
            }
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (spec.type == StageWidgetType::lockButton)
            owner.endUnlockPress();

        if (spec.type == StageWidgetType::tuner)
            owner.endTunerHold();

        if (held)
        {
            held = false;
            repaint();
        }
    }

private:
    enum class State { normal, warning, alert, active };

    struct Row
    {
        int index = -1;            // cue index; -1 for a heading
        juce::String number, name, patch;
        bool current = false, played = false;
        bool armed = false;        // tapped once: "Tap again to go to 6" (audit S2)
        bool operator== (const Row&) const = default;
    };

    struct Tile
    {
        int number = 0;
        kit::BlockInfo info;       // stomps
        juce::String label;        // pedals, meters
        bool on = false;
        int permille = 0;          // pedal position, meter level (outputs: left)
        int permille2 = 0;         // outputs: the right channel
        juce::String sub;          // outputs: "1/2"
        std::vector<float> curve;  // stomps: a G7's own response (its mini curve), else empty
        int gate = 0;              // stomps: a gate alone on it: 1 closed, 2 open (its OPEN line); else 0
        bool operator== (const Tile&) const = default;
    };

    struct Content
    {
        juce::String title, main, sub;
        State state = State::normal;
        std::vector<Row> rows;
        std::vector<Tile> tiles;
        bool operator== (const Content&) const = default;
    };

    struct Run
    {
        juce::String text;
        juce::Font font { juce::FontOptions() };
        juce::uint32 colour = colour::text;
        float x = 0.0f, baseline = 0.0f;
        juce::Justification justification = juce::Justification::left;
    };

    struct Mark { Icon icon; juce::Rectangle<float> box; juce::uint32 colour; };

    struct Bar
    {
        juce::Path track;
        juce::Rectangle<float> fill;
        juce::ColourGradient gradient;
        juce::uint32 solid = 0;
        float alpha = 1.0f;
    };

    //==========================================================================
    /** What the widget shows now (strings and states, no layout). */
    void gather (const StageSnapshot& snapshot, Content& out) const
    {
        const auto& show = owner.session.getShow();
        const auto cues = owner.session.getCues();
        const auto index = owner.session.getCurrentCue();
        const auto* cue = juce::isPositiveAndBelow (index, (int) cues.size()) ? cues[(size_t) index] : nullptr;
        const auto* chain = owner.engine.getChain();

        switch (spec.type)
        {
            case StageWidgetType::currentCue:
            {
                out.title = owner.session.getWords().item.toUpperCase();

                if (cue != nullptr && cue->number.isNotEmpty())
                    out.title << " " << cue->number;

                if (const auto path = owner.session.getSectionPath (index); path.isNotEmpty())
                    out.title << "   " << path.toUpperCase();

                out.main = cue != nullptr ? cue->name
                         : ! cues.empty() ? juce::String ("Ready")                                  // before the first cue
                         : (chain != nullptr ? chain->label : juce::String ("No cues"));
                break;
            }

            case StageWidgetType::nextCue:
            {
                const auto* next = juce::isPositiveAndBelow (index + 1, (int) cues.size()) ? cues[(size_t) index + 1] : nullptr;
                // "4 Shuffle": one space, as the board shows it.
                out.main = next != nullptr ? (next->number.isNotEmpty() ? next->number + " " : juce::String()) + next->name
                                           : juce::String ("End");
                out.sub = next != nullptr ? patchNameFor (show, *next) : juce::String();
                break;
            }

            case StageWidgetType::patchName:
            {
                out.main = chain != nullptr ? chain->label : juce::String ("-");

                // Under it, the input it plays (amber when the patch's own isn't on this computer).
                const auto& routing = owner.engine.getRouting();

                if (! routing.inputs.empty())
                {
                    const auto* patch = owner.session.getPatch (owner.session.getActivePatchId());
                    const auto wanted = patch != nullptr ? patch->inputName() : juce::String();
                    out.sub = routing.inputFor (wanted).name;

                    if (wanted.isNotEmpty() && routing.findInput (wanted) == nullptr)
                        out.state = State::warning;
                }
                break;
            }

            case StageWidgetType::cueNote:
                out.main = cue != nullptr ? cue->note : juce::String();
                out.sub = cue != nullptr ? cue->barMark : juce::String();
                break;

            case StageWidgetType::setList:
                gatherRows (show, index, out.rows);
                break;

            case StageWidgetType::stomps:
                if (chain != nullptr)
                {
                    for (int n = 1; n <= maxStomps; ++n)
                    {
                        Tile tile;
                        tile.number = n;

                        const PedalEqBlock* g7 = nullptr;
                        const GateBlock* gate = nullptr;
                        int blocksOnIt = 0;

                        for (auto& block : chain->getBlocks())
                        {
                            if (block->getStomp() != n)
                                continue;

                            if (tile.info.name.isEmpty())
                                tile.info = ChainStrip::describe (*block);
                            else
                                tile.info.name << " + " << block->getName();

                            tile.on = tile.on || block->isEnabled();
                            g7 = dynamic_cast<const PedalEqBlock*> (block.get());
                            gate = dynamic_cast<const GateBlock*> (block.get());
                            ++blocksOnIt;
                        }

                        // A G7 alone on its stomp: the widget with its mini curve (fx-g7-stomp-on).
                        if (g7 != nullptr && blocksOnIt == 1)
                            tile.curve = pedalEqCurve::response (*g7, g7Stomp::curvePoints);

                        // A gate alone on its stomp: OPEN, live (isOpen(), lock-free; fx-gate-stomps).
                        if (gate != nullptr && blocksOnIt == 1)
                            tile.gate = tile.on && gate->isOpen() ? 2 : 1;

                        if (tile.info.name.isNotEmpty())
                        {
                            tile.info.shape = kit::BlockInfo::Shape::pedal;   // stomps are pedals on stage, amps too
                            tile.info.on = tile.on;
                            out.tiles.push_back (tile);
                        }
                    }
                }
                break;

            case StageWidgetType::pedals:
                for (int n = 1; n <= maxExpressionPedals; ++n)
                {
                    const auto position = owner.engine.getMidiRouter().getPedalPosition (n);
                    const auto used = chain != nullptr && chain->usesExpression (n);

                    if (used || position >= 0.0f)
                    {
                        const auto permille = juce::roundToInt (juce::jlimit (0.0f, 1.0f, position) * 1000.0f);
                        out.tiles.push_back ({ n, {}, "EXP " + juce::String (n) + middot() + juce::String ((permille + 5) / 10) + "%",
                                               used, permille });
                    }
                }
                break;

            case StageWidgetType::meters:
            {
                // Fast up, slow down (about 20 dB a second), like a hardware meter.
                const float peaks[] = { snapshot.inputPeak, snapshot.outputPeak };

                for (int m = 0; m < 2; ++m)
                {
                    const auto db = juce::Decibels::gainToDecibels (peaks[m], -60.0f);
                    meterDb[m] = db > meterDb[m] ? db : juce::jmax (-60.0f, meterDb[m] - 0.7f);
                    out.tiles.push_back ({ m, {}, m == 0 ? "IN" : "OUT", peaks[m] > 0.89f,
                                           juce::roundToInt ((meterDb[m] + 60.0f) / 60.0f * 1000.0f) });
                }
                break;
            }

            case StageWidgetType::outputs:
            {
                // This computer's outputs: name, channels, both channels' level, muted.
                const auto& outputs = owner.engine.getRouting().outputs;

                for (int i = 0; i < (int) outputs.size() && i < routing::maxOutputs; ++i)
                {
                    const auto& o = outputs[(size_t) i];
                    const auto slot = owner.engine.getOutputSlot (o.name);
                    const auto muted = slot >= 0 ? owner.engine.isOutputMuted (slot) : o.mute;
                    int permille[2] {};

                    for (int ch = 0; ch < 2; ++ch)
                    {
                        // A mono output shows its one channel in both bars.
                        const auto peak = slot >= 0 ? snapshot.outputSlotPeaks[(size_t) slot][(size_t) (o.isStereo() ? ch : 0)] : 0.0f;
                        auto& held = outputDb[(size_t) i][(size_t) ch];
                        const auto db = juce::Decibels::gainToDecibels (peak, -60.0f);
                        held = db > held ? db : juce::jmax (-60.0f, held - 0.7f);
                        permille[ch] = juce::roundToInt ((held + 60.0f) / 60.0f * 1000.0f);
                    }

                    out.tiles.push_back ({ i, {}, o.name, muted, permille[0], permille[1], describeShortChannels (o) });
                }
                break;
            }

            case StageWidgetType::clock:
                out.main = juce::Time::getCurrentTime().formatted ("%H:%M");
                break;

            case StageWidgetType::health:
            {
                if (snapshot.audioProblem.isNotEmpty())
                {
                    out.title = "System";
                    out.main = "AUDIO LOST";
                    out.sub = juce::String (juce::CharPointer_UTF8 ("reconnecting\xe2\x80\xa6"));
                    out.state = State::alert;
                    break;
                }

                out.main = "CPU " + juce::String (juce::roundToInt (snapshot.cpu * 100.0)) + "%";
                out.sub = owner.recentOverrun ? "DROPOUT!" : (snapshot.onBattery ? "ON BATTERY" : "OK");
                out.sub << middot() << snapshot.overruns << (snapshot.overruns == 1 ? " dropout" : " dropouts");

                if (snapshot.roundTripMs > 0.0)
                    out.sub << middot() << juce::String (snapshot.roundTripMs, 1) << " ms";

                out.state = owner.recentOverrun || snapshot.onBattery || snapshot.cpu > warningCpu ? State::warning : State::normal;
                break;
            }

            case StageWidgetType::panicButton:
            {
                const auto panicState = owner.engine.getPanicState();
                out.main = "PANIC";
                out.state = panicState != AudioEngine::PanicState::none ? State::active : State::normal;
                out.sub = panicState == AudioEngine::PanicState::silent && owner.engine.getPanicMode() == AudioEngine::PanicMode::latch
                              ? juce::String ("silent - press to return")
                              : (out.state == State::active ? juce::String (juce::String (juce::CharPointer_UTF8 ("silencing\xe2\x80\xa6"))) : juce::String ("silence & reset all"));
                break;
            }

            case StageWidgetType::lockButton:
                out.main = owner.locked ? "LOCKED" : "LOCK";
                out.sub = owner.locked ? owner.unlockProgressText() : "click to lock" + middot() + "hold 1 s to unlock";
                out.state = owner.locked ? State::warning : State::normal;
                break;

            case StageWidgetType::nextButton:      out.main = "NEXT"; break;
            case StageWidgetType::previousButton:  out.main = "Back"; break;
            case StageWidgetType::text:            out.main = spec.text; break;
            case StageWidgetType::tuner:           break;
        }
    }

    /** A window of the running order around the current cue (it stays near
        the top), with act/scene headings; cut cues left out. As many rows as
        fit; if the end is reached first, earlier rows fill the space. */
    void gatherRows (const ShowModel& show, int index, std::vector<Row>& out) const
    {
        std::vector<Row> all;

        for (auto& r : owner.session.getRunningOrderRows())
        {
            if (r.item->kind == RunItem::Kind::section)
                all.push_back ({ -1, {}, r.item->name.toUpperCase(), {}, false, false });
            else if (r.cueIndex >= 0)
                all.push_back ({ r.cueIndex, r.item->number, r.item->name, patchNameFor (show, *r.item),
                                 r.cueIndex == index, r.cueIndex < index, r.cueIndex == owner.armedCue });
        }

        if (all.empty())
            return;

        int currentRow = 0;

        for (int i = 0; i < (int) all.size(); ++i)
            if (all[(size_t) i].current)
                currentRow = i;

        // Start one row above the current one, with its heading if that's directly above.
        auto first = juce::jmax (0, currentRow - 1);

        if (first > 0 && all[(size_t) first - 1].index < 0)
            --first;

        const auto k = rowScale();
        const auto available = (float) getHeight() - listTop() - listBottom();
        const auto heightOf = [&] (const Row& r)
        {
            return (r.index < 0 ? (float) (size::stageHeadingRow + size::stageHeadingPadBottom) : (float) size::stageListRow) * k;
        };

        auto end = first;   // one past the last row shown
        auto used = 0.0f;

        for (; end < (int) all.size(); ++end)
        {
            const auto h = heightOf (all[(size_t) end]) + (end > first ? (float) size::stageListGap * k : 0.0f);

            if (used + h > available)
                break;

            used += h;
        }

        if (end == (int) all.size())
        {
            while (first > 0 && used + heightOf (all[(size_t) first - 1]) + (float) size::stageListGap * k <= available)
                used += heightOf (all[(size_t) --first]) + (float) size::stageListGap * k;
        }

        out.assign (all.begin() + first, all.begin() + juce::jmax (first, end));
    }

    //==========================================================================
    float scale() const noexcept     { return owner.getContentScale(); }
    float rowScale() const noexcept  { return owner.getContentScale() * spec.textScale; }
    float chromeScale() const noexcept { return owner.getChromeScale(); }
    float listTop() const noexcept   { return 1.0f + (float) size::stageListTop * scale(); }
    float listBottom() const noexcept { return 1.0f + (float) size::stageListBottom * scale(); }
    float tagBottom() const noexcept { return tagBox.getBottom(); }

    /** A style's size at `k` times its reference size. */
    static float pxOf (const type::Style& style, float k)   { return style.px * k; }

    juce::Font fontFor (const type::Style& style, float px) const
    {
        return fontOfSize (style.weight, juce::jmax (1.0f, px), style.tracking, style.readout);
    }

    /** The style at `k` times its size, shrunk so `text` fits `width`. */
    juce::Font fitted (const type::Style& style, const juce::String& text, float k, float width, float maxHeight = 1.0e6f) const
    {
        const auto byHeight = maxHeight / type::normalLine;
        const auto px = fittedSize (style.weight, text, width, juce::jmin (pxOf (style, k), byHeight), 1.0f, style.tracking);
        return fontFor (style, px);
    }

    void addRun (const juce::String& text, const juce::Font& f, juce::uint32 colourToken, float x, float baseline,
                 juce::Justification j = juce::Justification::left)
    {
        if (text.isNotEmpty())
            runs.push_back ({ text, f, colourToken, x, baseline, j });
    }

    //==========================================================================
    void layOut()
    {
        runs.clear();
        marks.clear();
        bars.clear();
        hits.clear();
        rowFills.clear();
        armedRows.clear();
        stompTiles.clear();

        const auto W = (float) getWidth(), H = (float) getHeight();
        const auto s = scale(), k = rowScale();
        const auto b = 1.0f;   // the border

        layOutTag();

        if (W <= 2.0f || H <= 2.0f)
            return;

        switch (spec.type)
        {
            case StageWidgetType::currentCue:
            {
                const auto titleFont = fontFor (type::widgetTitle, pxOf (type::widgetTitle, s));
                const auto titleTop = juce::jmax (b + (float) size::widgetTitleY * s, tagBottom());   // never under the tag
                addRun (content.title, titleFont, colour::widgetTitle, b + (float) size::widgetTitleX * s,
                        baselineIn (titleFont, titleTop, lineOf (titleFont)));

                // The name: as big as fits, line height 1, its box ending 22 above the bottom.
                const auto left = b + (float) size::currentNameX * s;
                const auto bottom = H - b - (float) size::currentNameBottom * s;
                const auto room = bottom - (titleTop + lineOf (titleFont));
                const auto px = fittedSize (type::currentName.weight, content.main, W - 2.0f * left,
                                            juce::jmin ((float) size::stageCurrentBase * k, room), 1.0f, type::currentName.tracking);
                const auto nameFont = fontFor (type::currentName, px);
                addRun (ellipsized (nameFont, content.main, W - 2.0f * left), nameFont, colour::text, left, baselineIn (nameFont, bottom - px, px));
                break;
            }

            case StageWidgetType::nextCue:
            {
                const auto left = b + (float) size::widgetTextX * s, width = W - 2.0f * left;
                const auto bottom = H - b - (float) size::widgetTextBottom * s;
                const auto gapX = content.sub.isNotEmpty() ? (float) size::nextCueGap * s : 0.0f;
                auto mainFont = fontFor (type::nextCueName, pxOf (type::nextCueName, k));
                auto subFont = fontFor (type::nextCuePatch, pxOf (type::nextCuePatch, k));

                // Both shrink together until the name and some of the patch fit; a
                // long patch name is cut rather than shrinking everything.
                const auto total = textWidth (mainFont, content.main) + gapX
                                   + juce::jmin (textWidth (subFont, content.sub), width * size::nextCuePatchShare);
                const auto f = juce::jmin (1.0f, width / juce::jmax (1.0f, total), (bottom - tagBottom()) / juce::jmax (1.0f, lineOf (mainFont)));

                if (f < 1.0f)
                {
                    mainFont = fontFor (type::nextCueName, pxOf (type::nextCueName, k) * f);
                    subFont = fontFor (type::nextCuePatch, pxOf (type::nextCuePatch, k) * f);
                }

                const auto baseline = bottom - mainFont.getDescent();
                addRun (ellipsized (mainFont, content.main, width), mainFont, colour::text, left, baseline);
                const auto subX = left + textWidth (mainFont, content.main) + gapX * juce::jmin (1.0f, f);
                addRun (ellipsized (subFont, content.sub, left + width - subX), subFont, colour::textTertiary, subX, baseline);
                break;
            }

            case StageWidgetType::patchName:
            {
                const auto left = b + (float) size::widgetTextX * s;
                const auto bottom = H - b - (float) size::widgetTextBottom * s;
                // The input, right-aligned at the bottom: jack icon, name.
                auto nameRight = W - left;

                if (content.sub.isNotEmpty())
                {
                    const auto inputFont = fontFor (type::stagePatchInput, pxOf (type::stagePatchInput, k));
                    const auto right = W - b - (float) size::patchInputRight * s;
                    const auto inputBottom = H - b - (float) size::patchInputBottom * s;
                    const auto textW = juce::jmin (textWidth (inputFont, content.sub), W * 0.4f);
                    const auto icon = (float) size::patchInputIcon * k;
                    const auto ink = content.state == State::warning ? colour::amber : colour::textTertiary;
                    const auto lineH = lineOf (inputFont);
                    addRun (ellipsized (inputFont, content.sub, textW), inputFont, ink, right - textW, baselineIn (inputFont, inputBottom - lineH, lineH));
                    const auto iconX = right - textW - (float) size::patchInputGap * k - icon;
                    marks.push_back ({ Icon::jack, { iconX, inputBottom - lineH * 0.5f - icon * 0.5f, icon, icon }, ink });
                    nameRight = iconX - (float) size::widgetTextX * s;
                }

                const auto f = fitted (type::patchName, content.main, k, nameRight - left, bottom - tagBottom());
                addRun (ellipsized (f, content.main, nameRight - left), f, colour::text, left, bottom - f.getDescent());
                break;
            }

            case StageWidgetType::cueNote:   layOutNote (W, H); break;

            case StageWidgetType::clock:
            {
                const auto bottom = H - b - (float) size::clockBottom * s;
                const auto f = fitted (type::clock, content.main, k, W - 2.0f * b, bottom - tagBottom());
                addRun (content.main, f, colour::text, W * 0.5f, bottom - f.getDescent(), juce::Justification::horizontallyCentred);
                break;
            }

            case StageWidgetType::health:
            {
                const auto left = b + (float) size::healthX * s, width = W - left - b;
                const auto bottom = H - b - (float) size::healthBottom * s;
                const auto subFont = fitted (type::healthSub, content.sub, k, width);
                const auto mainFont = fitted (type::healthMain, content.main, k, width, bottom - lineOf (subFont) - tagBottom());
                const auto alert = content.state == State::alert;
                addRun (content.sub, subFont, alert ? colour::lostWidgetSub : content.state == State::warning ? colour::amber : colour::textTertiary,
                        left, bottom - subFont.getDescent());
                addRun (content.main, mainFont, alert ? colour::textStrong : colour::text,
                        left, bottom - lineOf (subFont) - mainFont.getDescent());
                break;
            }

            case StageWidgetType::lockButton:
            {
                // Icon, label and hint, centred below the tag.
                const auto margin = (float) size::widgetTextX * s;
                const auto hintFont = fitted (type::lockHint, content.sub, k, W - 2.0f * margin);
                const auto labelFont = fitted (type::lockLabel, content.main, k, W - 2.0f * margin);
                const auto gapY = (float) size::lockGap * k;
                auto icon = (float) size::lockIcon * k;
                const auto top = b + (float) size::lockPadTop * s;
                const auto room = H - b - top;
                auto blockH = icon + gapY + lineOf (labelFont) + gapY + lineOf (hintFont);

                if (blockH > room)   // small widget: the icon gives way first
                {
                    icon = juce::jmax (0.0f, icon - (blockH - room));
                    blockH = icon + gapY + lineOf (labelFont) + gapY + lineOf (hintFont);
                }

                auto y = top + (room - blockH) * 0.5f;
                const auto ink = owner.locked ? colour::amber : colour::text;

                if (icon > 0.0f)
                    marks.push_back ({ Icon::lock, { W * 0.5f - icon * 0.5f, y, icon, icon }, ink });

                y += icon + gapY;
                addRun (content.main, labelFont, ink, W * 0.5f, baselineIn (labelFont, y, lineOf (labelFont)), juce::Justification::horizontallyCentred);
                y += lineOf (labelFont) + gapY;
                addRun (content.sub, hintFont, colour::textTertiary, W * 0.5f, baselineIn (hintFont, y, lineOf (hintFont)),
                        juce::Justification::horizontallyCentred);
                break;
            }

            case StageWidgetType::panicButton:
            {
                const auto margin = (float) size::widgetTextX * s;
                const auto top = b + (float) size::panicPadTop * s;
                const auto room = H - b - top;
                const auto subFont = fitted (type::panicHint, content.sub, k, W - 2.0f * margin);
                const auto mainFont = fitted (type::panicLabel, content.main, k, W - 2.0f * margin, room - lineOf (subFont));
                const auto y = top + (room - lineOf (mainFont) - lineOf (subFont)) * 0.5f;
                addRun (content.main, mainFont, colour::textStrong, W * 0.5f, baselineIn (mainFont, y, lineOf (mainFont)),
                        juce::Justification::horizontallyCentred);
                addRun (content.sub, subFont, colour::panicSub, W * 0.5f,
                        baselineIn (subFont, y + lineOf (mainFont), lineOf (subFont)), juce::Justification::horizontallyCentred);
                break;
            }

            case StageWidgetType::previousButton:
            case StageWidgetType::nextButton:
            {
                // "◂ Back" / "NEXT ▸": text and a triangle centred together.
                const auto next = spec.type == StageWidgetType::nextButton;
                const auto& style = next ? type::nextButton : type::backButton;
                const auto margin = (float) size::widgetTextX * s;
                const auto top = b + (float) size::stageButtonPadTop * s;
                const auto room = H - b - top;
                auto f = fontFor (style, pxOf (style, k));
                auto triangle = f.getAscent() * size::stageTriangle;
                const auto gapX = (float) size::stageTriangleGap * k;
                const auto group = textWidth (f, content.main) + gapX + triangle;
                const auto shrink = juce::jmin (1.0f, (W - 2.0f * margin) / juce::jmax (1.0f, group), room / juce::jmax (1.0f, lineOf (f)));

                if (shrink < 1.0f)
                {
                    f = fontFor (style, pxOf (style, k) * shrink);
                    triangle *= shrink;
                }

                const auto textW = textWidth (f, content.main);
                const auto groupW = textW + gapX * shrink + triangle;
                const auto x = (W - groupW) * 0.5f;
                const auto baseline = baselineIn (f, top + (room - lineOf (f)) * 0.5f, lineOf (f));
                const auto ink = next ? colour::textStrong : colour::textSoft;
                const auto capCentre = baseline - f.getAscent() * size::stageCapCentre;
                const auto textX = next ? x : x + triangle + gapX * shrink;
                const auto triangleX = next ? x + textW + gapX * shrink : x;
                addRun (content.main, f, ink, textX, baseline);
                marks.push_back ({ next ? Icon::triangleRight : Icon::triangleLeft,
                                   { triangleX, capCentre - triangle * 0.5f, triangle, triangle }, ink });
                break;
            }

            case StageWidgetType::text:
            {
                const auto margin = (float) size::widgetTextX * s;
                const auto lines = juce::StringArray::fromLines (content.main);
                auto px = pxOf (type::stageText, k);

                for (auto& line : lines)
                    px = fittedSize (type::stageText.weight, line, W - 2.0f * margin, px, 1.0f);

                const auto room = H - b - tagBottom() - margin;
                px = juce::jmin (px, room / ((float) lines.size() * type::normalLine));
                const auto f = fontFor (type::stageText, px);
                auto y = tagBottom() + (room - lineOf (f) * (float) lines.size()) * 0.5f;

                for (auto& line : lines)
                {
                    addRun (line, f, colour::text, W * 0.5f, baselineIn (f, y, lineOf (f)), juce::Justification::horizontallyCentred);
                    y += lineOf (f);
                }
                break;
            }

            case StageWidgetType::setList:  layOutList (W, H); break;
            case StageWidgetType::stomps:   layOutStomps (W, H); break;
            case StageWidgetType::pedals:   layOutPedals (W, H); break;
            case StageWidgetType::meters:   layOutMeters (W, H); break;
            case StageWidgetType::outputs:  layOutOutputs (W, H); break;

            case StageWidgetType::tuner:
            {
                const auto margin = (float) size::widgetTextX * s;
                tuner->setBounds (juce::Rectangle<float> (margin, tagBottom() + margin * 0.5f, W - 2.0f * margin,
                                                          H - tagBottom() - margin * 1.5f).getSmallestIntegerContainer());
                break;
            }
        }
    }

    /** On the live Stage (BStage, 19 Nov) there are no name tags: Patch, Next cue
        and Cue note carry a heading instead ("PATCH", "NEXT", the bar mark or
        "NOTE"). The tags stay in the layout editor, where they name the widgets. */
    juce::String headingFor() const
    {
        switch (spec.type)
        {
            case StageWidgetType::patchName: return "PATCH";
            case StageWidgetType::nextCue:   return "NEXT";
            case StageWidgetType::cueNote:   return content.sub.isNotEmpty() ? content.sub.toUpperCase() : juce::String ("NOTE");
            default:                         return {};
        }
    }

    void layOutTag()
    {
        if (! owner.isEditingLayout())
        {
            tagLines.clear();
            heading = headingFor();
            const auto s = scale();

            if (heading.isEmpty())
            {
                tagBox = { 1.0f, 1.0f, 0.0f, 0.0f };   // content starts under the border
                return;
            }

            headingFont = fontFor (type::widgetHeading, pxOf (type::widgetHeading, s));
            tagBox = { 1.0f + (float) size::widgetTextX * s, 1.0f + (float) size::widgetHeadingY * s,
                       juce::jmax (0.0f, (float) getWidth() - 2.0f - 2.0f * (float) size::widgetTextX * s), lineOf (headingFont) };
            return;
        }

        heading.clear();

        // The widget type's name at (6, 6) inside the border; two lines in a narrow widget.
        const auto c = chromeScale();
        const auto f = fontFor (type::widgetTag, type::widgetTag.px * c);
        const auto inset = 1.0f + (float) size::widgetTagInset * c;
        const auto padX = (float) size::widgetTagPadX * c;
        const auto maxW = juce::jmax (0.0f, (float) getWidth() - inset - 1.0f);
        const auto name = content.title.isNotEmpty() && spec.type == StageWidgetType::health ? content.title : describe (spec.type);

        tagLines = { name };
        auto w = textWidth (f, name) + 2.0f * padX;

        if (w > maxW)
        {
            tagLines = wrapped (f, name, maxW - 2.0f * padX);

            while (tagLines.size() > 2)
                tagLines.remove (tagLines.size() - 1);

            w = maxW;
        }

        const auto lineH = lineOf (f);
        tagBox = { inset, inset, w, juce::jmax ((float) size::widgetTagH * c, lineH * (float) tagLines.size() + 2.0f * c) };
        tagFont = f;
    }

    void layOutNote (float W, float H)
    {
        // The note (wrapped if long), the bar mark under it; from the bottom up.
        const auto s = scale(), k = rowScale(), b = 1.0f;
        const auto left = b + (float) size::widgetTextX * s, width = W - 2.0f * left;
        auto bottom = H - b - (float) size::cueNoteBottom * s;
        const auto barFont = fitted (type::cueBar, content.sub, k, width);

        if (content.sub.isNotEmpty() && heading.isEmpty())   // on the live Stage the bar mark is the heading
        {
            addRun (content.sub, barFont, colour::textTertiary, left, bottom - barFont.getDescent());
            bottom -= lineOf (barFont) + (float) size::cueNoteGap * k;
        }

        if (content.main.isEmpty())
            return;

        // Shrink until the wrapped note fits the height above.
        const auto room = bottom - tagBottom();
        auto px = pxOf (type::cueNote, k);
        juce::StringArray lines;

        for (;;)
        {
            const auto f = fontFor (type::cueNote, px);
            lines = wrapped (f, content.main, width);

            if (lineOf (f) * (float) lines.size() <= room || px <= type::minTextPx)
                break;

            px *= type::shrinkStep;
        }

        const auto f = fontFor (type::cueNote, px);

        for (int i = lines.size(); --i >= 0;)
        {
            addRun (ellipsized (f, lines[i], width), f, colour::text, left, bottom - f.getDescent());
            bottom -= lineOf (f);

            if (bottom - lineOf (f) < tagBottom() - lineOf (f) * 0.5f)
                break;   // no more room: the first lines give way
        }
    }

    void layOutList (float W, float H)
    {
        const auto s = scale(), k = rowScale(), b = 1.0f;
        const auto x0 = b + (float) size::stageListX * s, rowW = W - 2.0f * x0;
        auto y = listTop();

        if (content.rows.empty())
        {
            const auto f = fitted (type::stageEmpty, "No cues yet", k, rowW);
            addRun ("No cues yet", f, colour::textMuted, W * 0.5f, baselineIn (f, (H - lineOf (f)) * 0.5f, lineOf (f)),
                    juce::Justification::horizontallyCentred);
            return;
        }

        const auto padX = (float) size::stageListPadX * k;
        const auto numberFont = fontFor (type::stageListNumber, pxOf (type::stageListNumber, k));
        const auto nameFont = fontFor (type::stageListName, pxOf (type::stageListName, k));
        const auto patchFont = fontFor (type::stageListPatch, pxOf (type::stageListPatch, k));
        const auto headingFont = fontFor (type::stageListHeading, pxOf (type::stageListHeading, k));

        for (auto& row : content.rows)
        {
            if (row.index < 0)
            {
                // Heading: bottom-aligned in 30, 3 under it.
                const auto h = (float) size::stageHeadingRow * k;
                addRun (ellipsized (headingFont, row.name, rowW - 2.0f * padX), headingFont, colour::amberSection, x0 + padX,
                        y + h - headingFont.getDescent());
                y += h + (float) size::stageHeadingPadBottom * k + (float) size::stageListGap * k;
                continue;
            }

            const auto h = (float) size::stageListRow * k;
            const juce::Rectangle<float> r (x0, y, rowW, h);
            hits.push_back ({ r, row.index });

            if (row.current)
                rowFills.push_back (r);

            if (row.armed)
                armedRows.push_back (r);

            // Armed: the patch column says what a second tap does.
            const auto patch = row.armed ? "Tap again to go to " + row.number : row.patch;
            auto inner = r.reduced (padX, 0.0f);
            const auto numberX = inner.getX();
            inner.removeFromLeft ((float) (size::stageListNumberW + size::stageListCellGap) * k);
            const auto patchW = juce::jmin (textWidth (patchFont, patch), inner.getWidth() * (row.armed ? 0.6f : 0.45f));
            const auto nameW = inner.getWidth() - patchW - (patchW > 0.0f ? (float) size::stageListCellGap * k : 0.0f);

            addRun (row.number, numberFont, row.current ? colour::textStrong : colour::stageNumberDim, numberX,
                    baselineIn (numberFont, y, h));
            addRun (ellipsized (nameFont, row.name, nameW), nameFont, row.played ? colour::textDim : colour::text, inner.getX(),
                    baselineIn (nameFont, y, h));
            addRun (ellipsized (patchFont, patch, patchW), patchFont,
                    row.armed ? colour::amber : row.current ? colour::selectedRowSub : colour::textMuted,
                    inner.getRight(), baselineIn (patchFont, y, h), juce::Justification::right);
            y += h + (float) size::stageListGap * k;
        }
    }

    void layOutStomps (float W, float H)
    {
        const auto s = scale(), k = rowScale(), b = 1.0f;
        const auto count = (int) content.tiles.size();

        if (count == 0)
        {
            const auto f = fitted (type::stageEmpty, "No stomp switches in this patch", k, W - 2.0f * (float) size::stompsX * s);
            addRun ("No stomp switches in this patch", f, colour::textMuted, W * 0.5f,
                    baselineIn (f, (H - lineOf (f)) * 0.5f, lineOf (f)), juce::Justification::horizontallyCentred);
            return;
        }

        // Lit tiles (BStage, audit S7), 112 x 147 at the reference size, 22 apart,
        // bottom-aligned; smaller when they don't fit. The state is a word, not only a light.
        const auto left = b + (float) size::stompsX * s, right = W - b - (float) size::stompsRight * s;
        const auto bottom = H - b - (float) size::stompsBottom * s;
        const auto gapX = (float) size::stompsGap * s;
        auto tallest = (float) size::stompTileH;

        for (const auto& t : content.tiles)
            if (! t.curve.empty() || t.gate != 0)
                tallest = (float) juce::jmax (g7Stomp::tileH, gateStomp::tileH);

        auto p = k;
        p = juce::jmin (p, (bottom - tagBottom() - gapX * 0.25f) / tallest);
        p = juce::jmin (p, (right - left - gapX * (float) (count - 1)) / ((float) size::stompTileW * (float) count));
        p = juce::jmax (0.05f, p);
        const auto w = (float) size::stompTileW * p;

        for (int i = 0; i < count; ++i)
        {
            const auto& tile = content.tiles[(size_t) i];
            const auto mini = ! tile.curve.empty();
            const auto gate = tile.gate != 0;
            const auto h = (float) (mini ? g7Stomp::tileH : gate ? gateStomp::tileH : size::stompTileH) * p;
            const juce::Rectangle<float> r (left + (float) i * (w + gapX), bottom - h, w, h);
            StompTile st;
            st.tile = r;
            st.on = tile.on;
            st.scale = p;
            const auto footTop = mini ? g7Stomp::footTop : gate ? gateStomp::footTop : size::stompFootTop;
            const auto footH = gate ? gateStomp::foot : size::stompFootH;
            const auto room = gate ? gateStomp::foot : g7Stomp::footRoom (mini);
            st.foot = juce::Rectangle<float> ((float) size::stompFootW * p, (float) footH * p)
                          .withCentre ({ r.getCentreX(), r.getY() + ((float) footTop + (float) room * 0.5f) * p });

            if (mini)
            {
                st.well = juce::Rectangle<float> ((float) fx::size::miniCurveW * p, (float) g7Stomp::wellH * p)
                              .withPosition (r.getCentreX() - (float) fx::size::miniCurveW * p * 0.5f, r.getY() + (float) g7Stomp::wellTop * p);
                st.curve = tile.curve;
            }

            if (gate)
            {
                // OPEN: the LED and the word, centred together.
                const auto openFont = fontFor (gateStomp::openStyle, pxOf (gateStomp::openStyle, p));
                const auto word = theme::paint::caps (gateStomp::openStyle, "OPEN");
                const auto wordW = textWidth (openFont, word);
                const auto ledD = (float) gateStomp::led * p, gapW = (float) gateStomp::ledGap * p;
                const auto x0 = r.getCentreX() - (ledD + gapW + wordW) * 0.5f;
                const auto y = r.getY() + (float) gateStomp::openTop * p;
                st.led = juce::Rectangle<float> (x0, y + ((float) gateStomp::openH * p - ledD) * 0.5f, ledD, ledD);
                st.open = tile.gate == 2;
                addRun (word, openFont, st.open ? gateStomp::openInk : gateStomp::closedInk, x0 + ledD + gapW + wordW * 0.5f,
                        baselineIn (openFont, y, (float) gateStomp::openH * p), juce::Justification::horizontallyCentred);
            }

            stompTiles.push_back (st);

            const auto textW = w - 8.0f * p;
            const auto name = tile.info.name.toUpperCase();
            const auto nameFont = fitted (type::stompName, name, p, textW);
            const auto stateFont = fontFor (type::stompState, pxOf (type::stompState, p));
            const auto labelFont = fontFor (type::stompLabel, pxOf (type::stompLabel, p));
            const auto line = [&] (const juce::String& text, const juce::Font& f, juce::uint32 ink, int top)
            {
                const auto y = r.getY() + (float) top * p;
                addRun (ellipsized (f, text, textW), f, ink, r.getCentreX(), baselineIn (f, y, lineOf (f)), juce::Justification::horizontallyCentred);
            };
            line (name, nameFont, colour::textTertiary, size::stompNameTop);
            line (tile.on ? "ON" : "OFF", stateFont, tile.on ? colour::textStrong : colour::textDim, size::stompStateTop);
            line ("Stomp " + juce::String (tile.number), labelFont, colour::textTertiary,
                  mini ? g7Stomp::labelTop : gate ? gateStomp::labelTop : size::stompLabelTop);
            hits.push_back ({ r, tile.number });
        }
    }

    void layOutPedals (float W, float H)
    {
        const auto s = scale(), k = rowScale(), b = 1.0f;

        if (content.tiles.empty())
        {
            const auto lines = wrapped (fontFor (type::stageEmpty, pxOf (type::stageEmpty, k)), "No expression pedals", W - 2.0f * b - 2.0f * (float) size::stageEmptyPadX * s);
            const auto f = fontFor (type::stageEmpty, pxOf (type::stageEmpty, k));
            auto y = (H - lineOf (f) * (float) lines.size()) * 0.5f;

            for (auto& line : lines)
            {
                addRun (line, fitted (type::stageEmpty, line, k, W - 2.0f * b), colour::textMuted, W * 0.5f,
                        baselineIn (f, y, lineOf (f)), juce::Justification::horizontallyCentred);
                y += lineOf (f);
            }
            return;
        }

        // One bar per pedal, each in its own column: track 40 % of the column, label under it.
        const auto columnW = (W - 2.0f * b) / (float) content.tiles.size();
        const auto top = b + (float) size::barsTop * s, bottom = H - b - (float) size::barsBottom * s;
        const auto labelBottom = H - b - (float) size::barsLabelBottom * s;

        for (size_t i = 0; i < content.tiles.size(); ++i)
        {
            const auto& tile = content.tiles[i];
            const auto columnX = b + columnW * (float) i;
            const auto inset = columnW * size::pedalTrackInset;
            const juce::Rectangle<float> track (columnX + inset, top, juce::jmax (0.0f, columnW - 2.0f * inset), juce::jmax (0.0f, bottom - top));

            Bar bar;
            bar.track.addRoundedRectangle (track, (float) size::pedalTrackRadius);
            bar.fill = track.withTrimmedTop (track.getHeight() * (1.0f - (float) tile.permille / 1000.0f));
            bar.gradient = juce::ColourGradient::vertical (paint::c (colour::expressionTop).withMultipliedAlpha (tile.on ? 1.0f : state::disabledAlpha),
                                                           bar.fill.getY(),
                                                           paint::c (colour::expressionBot).withMultipliedAlpha (tile.on ? 1.0f : state::disabledAlpha),
                                                           bar.fill.getBottom());
            bars.push_back (std::move (bar));

            const auto f = fitted (type::barLabel, tile.label, k, columnW - 2.0f * b);
            addRun (tile.label, f, colour::textTertiary, columnX + columnW * 0.5f, labelBottom - f.getDescent(),
                    juce::Justification::horizontallyCentred);
        }
    }

    void layOutMeters (float W, float H)
    {
        const auto s = scale(), k = rowScale(), b = 1.0f;
        const auto inner = W - 2.0f * b;
        const auto left = b + inner * size::meterBarsInset, width = inner * (1.0f - 2.0f * size::meterBarsInset);
        const auto gapX = (float) size::meterBarsGap * s;
        const auto barW = juce::jmax (0.0f, (width - gapX) * 0.5f);
        const auto top = b + (float) size::barsTop * s, bottom = H - b - (float) size::barsBottom * s;
        const auto labelBottom = H - b - (float) size::barsLabelBottom * s;

        for (size_t i = 0; i < content.tiles.size() && i < 2; ++i)
        {
            const auto& tile = content.tiles[i];
            const juce::Rectangle<float> track (left + (float) i * (barW + gapX), top, barW, juce::jmax (0.0f, bottom - top));
            const auto level = (float) tile.permille / 1000.0f;

            Bar bar;
            bar.track.addRoundedRectangle (track, (float) size::meterBarRadius);
            bar.fill = track.withTrimmedTop (track.getHeight() * (1.0f - level));

            if (tile.on)   // clipping
            {
                bar.solid = colour::stageMeterClip;
            }
            else
            {
                // Green to half way up the track, then towards yellow at the top of the level.
                bar.gradient = juce::ColourGradient::vertical (paint::c (colour::stageMeterLow), track.getBottom(),
                                                               paint::c (level > 0.5f ? colour::stageMeterHigh : colour::stageMeterLow),
                                                               juce::jmin (bar.fill.getY(), track.getBottom() - 1.0f));

                if (level > 0.5f)
                    bar.gradient.addColour (0.5f / level, paint::c (colour::stageMeterLow));
            }

            bars.push_back (std::move (bar));

            // Labels spread as the board's "space-around": at a quarter and three quarters.
            const auto centre = b + inner * (i == 0 ? 0.25f : 0.75f);
            const auto f = fitted (type::barLabel, tile.label, k, inner * 0.5f);
            addRun (tile.label, f, colour::textTertiary, centre, labelBottom - f.getDescent(), juce::Justification::horizontallyCentred);
        }
    }

    /** A column per output: name and channels, two level bars with "live" or
        "muted" beside them, and the big Mute / MUTED under them. */
    void layOutOutputs (float W, float H)
    {
        const auto s = scale(), k = rowScale(), b = 1.0f;
        const auto count = (int) content.tiles.size();

        // The buttons: one per output, made only when the count changes.
        while (mutes.size() > count)
            mutes.removeLast();

        while (mutes.size() < count)
        {
            auto* mute = mutes.add (new kit::MuteButton (kit::MuteButton::Style::stage));
            mute->onClick = [this, mute]
            {
                const auto index = mutes.indexOf (mute);

                // Locked: nothing changes (the button goes back as it was).
                if (owner.locked || ! juce::isPositiveAndBelow (index, (int) content.tiles.size()))
                {
                    mute->setToggleState (! mute->getToggleState(), juce::dontSendNotification);
                    return;
                }

                if (owner.onMuteOutput != nullptr)
                    owner.onMuteOutput (content.tiles[(size_t) index].label, mute->getToggleState());
            };
            noFocus (*mute);
            addAndMakeVisible (mute);
        }

        if (count == 0)
            return;

        const auto padX = (float) size::stageOutputsPadX * s, gap = (float) size::stageOutputsGap * s;
        const auto pitch = (W - 2.0f * padX + gap) / (float) count;
        const auto columnW = juce::jmax (0.0f, pitch - gap);
        const auto muteH = (float) size::stageOutputMuteH * s;
        const auto muteTop = H - b - (float) size::stageOutputBottom * s - muteH;
        const auto nameTop = juce::jmax (b + (float) size::stageOutputNameTop * s, tagBottom());
        const auto nameH = (float) size::stageOutputNameH * s;
        const auto meterTop = b + (float) size::stageOutputMeterTop * s;
        const auto meterBottom = muteTop - (float) size::stageOutputMeterToMute * s;
        const auto barW = (float) size::stageOutputMeterW * s, barGap = (float) size::stageOutputMeterGap * s;
        const auto nameFont = fontFor (type::stageOutputName, pxOf (type::stageOutputName, k));
        const auto channelsFont = fontFor (type::stageOutputChannels, pxOf (type::stageOutputChannels, k));
        const auto stateFont = fontFor (type::stageOutputState, pxOf (type::stageOutputState, k));

        for (int i = 0; i < count; ++i)
        {
            const auto& tile = content.tiles[(size_t) i];
            const auto x = b + padX + (float) i * pitch;

            // Name, then its channels; the name gives way first.
            const auto channelsW = textWidth (channelsFont, tile.sub);
            const auto nameW = juce::jmin (textWidth (nameFont, tile.label), columnW - channelsW - (float) size::stageOutputChannelsGap * k);
            addRun (ellipsized (nameFont, tile.label, juce::jmax (0.0f, nameW)), nameFont, colour::text, x, baselineIn (nameFont, nameTop, nameH));
            addRun (tile.sub, channelsFont, colour::widgetTitle, x + juce::jmax (0.0f, nameW) + (float) size::stageOutputChannelsGap * k,
                    baselineIn (nameFont, nameTop, nameH));

            // The two bars (green, towards yellow above half way), as the level meters.
            for (int ch = 0; ch < 2; ++ch)
            {
                const juce::Rectangle<float> track (x + (float) ch * (barW + barGap), meterTop, barW, juce::jmax (0.0f, meterBottom - meterTop));
                const auto level = (float) (ch == 0 ? tile.permille : tile.permille2) / 1000.0f;
                Bar bar;
                bar.track.addRoundedRectangle (track, (float) size::meterBarRadius);
                bar.fill = track.withTrimmedTop (track.getHeight() * (1.0f - level));
                bar.gradient = juce::ColourGradient::vertical (paint::c (colour::stageMeterLow), track.getBottom(),
                                                               paint::c (level > 0.5f ? colour::stageMeterHigh : colour::stageMeterLow),
                                                               juce::jmin (bar.fill.getY(), track.getBottom() - 1.0f));

                if (level > 0.5f)
                    bar.gradient.addColour (0.5f / level, paint::c (colour::stageMeterLow));

                bars.push_back (std::move (bar));
            }

            addRun (tile.on ? "muted" : "live", stateFont, tile.on ? colour::danger : colour::textTertiary,
                    x + (float) size::stageOutputStateX * s, meterBottom - stateFont.getDescent());

            auto* mute = mutes[i];
            mute->setBounds (juce::Rectangle<float> (x, muteTop, columnW, muteH).getSmallestIntegerContainer());
            mute->setTextScale (k);
            mute->setToggleState (tile.on, juce::dontSendNotification);
            mute->setTitle ((tile.on ? "Unmute " : "Mute ") + tile.label);
        }
    }

    //==========================================================================
    void paintFrame (juce::Graphics& g) const
    {
        const auto r = getLocalBounds().toFloat();
        const auto radius = (float) size::widgetRadius;
        const auto type = spec.type;
        const auto alert = type == StageWidgetType::panicButton || (type == StageWidgetType::health && content.state == State::alert);
        auto border = colour::widgetBorder;

        if (isOutlinedAtRest())
        {
            // At rest, outlined: the widget's own dark fill and a 2 px border in its colour.
            g.setColour (paint::c (colour::widget));
            g.fillRoundedRectangle (r, radius);
            g.setColour (paint::c (type == StageWidgetType::panicButton ? colour::panicBorder : colour::accent));
            g.drawRoundedRectangle (r.reduced (1.0f), radius - 1.0f, (float) size::stageOutlineAtRest);
            return;
        }

        if (alert || type == StageWidgetType::nextButton)
        {
            paint::verticalGradient (g, r, alert ? colour::panicTop : colour::primaryTop, alert ? colour::panicBot : colour::primaryBot, radius);

            if (content.state == State::active)   // panic while it silences
            {
                g.setColour (paint::c (colour::textStrong).withAlpha (state::activeLighten));
                g.fillRoundedRectangle (r, radius);
            }

            border = alert ? colour::panicBorder : colour::primaryBorder;
        }
        else if (type == StageWidgetType::stomps)
        {
            // The pedal board: chain-board fill with an inset shadow along the top.
            g.setColour (paint::c (colour::chainBoard));
            g.fillRoundedRectangle (r, radius);
            const juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (r.reduced (1.0f).toNearestInt());
            g.setGradientFill (juce::ColourGradient::vertical (paint::c (colour::stageBoardShadow), r.getY() + 1.0f,
                                                               paint::c (colour::stageBoardShadow).withAlpha (0.0f),
                                                               r.getY() + 1.0f + (float) size::stageShadowH));
            g.fillRect (r.withHeight ((float) size::stageShadowH + 1.0f));
        }
        else
        {
            g.setColour (paint::c (colour::widget));
            g.fillRoundedRectangle (r, radius);
        }

        g.setColour (paint::c (border));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }

    void paintTag (juce::Graphics& g) const
    {
        if (heading.isNotEmpty())
        {
            paint::text (g, heading, tagBox, type::widgetHeading, colour::widgetTitle, juce::Justification::topLeft);
            return;
        }

        if (tagBox.isEmpty() || tagLines.isEmpty())
            return;

        g.setColour (paint::c (colour::widgetTagFill));
        g.fillRoundedRectangle (tagBox, (float) size::widgetTagRadius);
        g.setColour (paint::c (colour::widgetTagText));
        g.setFont (tagFont);
        const auto padX = (float) size::widgetTagPadX * chromeScale();
        const auto lineH = lineOf (tagFont);
        auto y = tagBox.getY() + (tagBox.getHeight() - lineH * (float) tagLines.size()) * 0.5f;

        for (auto& line : tagLines)
        {
            g.drawSingleLineText (line, juce::roundToInt (tagBox.getX() + padX), juce::roundToInt (y + tagFont.getAscent()));
            y += lineH;
        }
    }

    StageView& owner;
    Content content;
    mutable float meterDb[2] = { -60.0f, -60.0f };
    mutable std::array<std::array<float, 2>, routing::maxOutputs> outputDb {};   // the Outputs widget's held levels (set to -60 at first)

    std::vector<Run> runs;
    std::vector<Mark> marks;
    std::vector<Bar> bars;
    std::vector<juce::Rectangle<float>> rowFills, armedRows;
    std::vector<std::pair<juce::Rectangle<float>, int>> hits;   // set list rows (cue index), pedals (stomp number)
    juce::StringArray tagLines;
    juce::String heading;     // the live Stage's heading (no tag there)
    juce::Font headingFont { juce::FontOptions() };
    juce::Rectangle<float> tagBox;
    juce::Font tagFont { juce::FontOptions() };

    struct StompTile
    {
        juce::Rectangle<float> tile, foot, well;   // well: a G7's mini curve (else empty)
        juce::Rectangle<float> led;                // a gate's OPEN LED (else empty)
        bool on = false, open = false;
        float scale = 1.0f;
        std::vector<float> curve;
    };
    /** A G7's mini curve (fx-g7-stomp-on): the well, the 0 dB line and the
        response, 20 Hz to 20 kHz across the well less 7 px a side, ±15 dB to
        4 px from its edges; the whole at 45 % while the stomp is off. */
    static void paintMiniCurve (juce::Graphics& g, const StompTile& stomp)
    {
        const auto p = stomp.scale;
        const auto alpha = stomp.on ? 1.0f : fx::colour::offCurveAlpha;
        const auto& well = stomp.well;
        g.setColour (paint::c (fx::colour::miniCurveWell).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (well, 3.0f * p);

        const auto x0 = well.getX() + (float) g7Stomp::insetX * p, x1 = well.getRight() - (float) g7Stomp::insetX * p;
        const auto mid = well.getCentreY(), half = well.getHeight() * 0.5f - (float) g7Stomp::insetY * p;
        g.setColour (paint::c (fx::colour::miniCurveZero).withMultipliedAlpha (alpha));
        g.fillRect (juce::Rectangle<float> (x0, mid - 0.5f * p, x1 - x0, p));

        juce::Path line;
        const auto n = (int) stomp.curve.size();

        for (int i = 0; i < n; ++i)
        {
            const auto x = x0 + (x1 - x0) * (float) i / (float) juce::jmax (1, n - 1);
            const auto y = mid - juce::jlimit (-1.0f, 1.0f, stomp.curve[(size_t) i] / fx::g7::curveRangeDb) * half;
            i == 0 ? line.startNewSubPath (x, y) : line.lineTo (x, y);
        }

        g.setColour (paint::c (fx::colour::miniCurveLine).withMultipliedAlpha (alpha));
        g.strokePath (line, juce::PathStrokeType (1.6f * p, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    std::vector<StompTile> stompTiles;   // the Stomp switches widget's lit tiles
    juce::OwnedArray<kit::MuteButton> mutes;   // the Outputs widget's Mute / MUTED
    std::unique_ptr<TunerDisplay> tuner;
};

//==============================================================================
/** Edit layout mode: sits over the widgets on the artboard and moves and
    resizes them in whole cells (snapping to the grid). Changes are saved when
    the mouse is let go. The selected widget gets the accent border, a halo,
    a blue name tag and handles on its right edge, bottom edge and corner. */
class StageView::Editor final : public juce::Component
{
public:
    explicit Editor (int gapPx) : gap (gapPx)
    {
        noFocus (*this);
        addChildComponent (dropBox);
    }

    void setGap (int gapPx)
    {
        gap = gapPx;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (widgets.empty())
        {
            paint::text (g, "Empty layout: \"+ Widget\" or double-click to add one", getLocalBounds().toFloat(),
                         type::subToolbarTitle, colour::textMuted, juce::Justification::centred);
            return;
        }

        if (! juce::isPositiveAndBelow (selected, (int) widgets.size()))
            return;

        const auto r = bounds (widgets[(size_t) selected]).toFloat();
        const auto halo = (float) size::selectionHalo, border = (float) size::selectionBorder;
        const auto radius = (float) size::widgetRadius;

        g.setColour (paint::c (colour::selectionHalo));
        g.drawRoundedRectangle (r.expanded (halo * 0.5f), radius + halo * 0.5f, halo);
        g.setColour (paint::c (colour::accent));
        g.drawRoundedRectangle (r.reduced (border * 0.5f), radius, border);

        // The name tag turns blue.
        const auto f = font (type::widgetTagPreview);
        const auto name = describe (widgets[(size_t) selected].type);
        const auto inset = border + (float) size::widgetTagInset * tagScale();
        const juce::Rectangle<float> tag (r.getX() + inset, r.getY() + inset,
                                          juce::jmin (r.getWidth() - 2.0f * inset, textWidth (f, name) + 2.0f * (float) size::widgetTagPadX * tagScale()),
                                          lineOf (f) + 2.0f);
        g.setColour (paint::c (colour::primaryBot));
        g.fillRoundedRectangle (tag, (float) size::widgetTagRadius);
        paint::text (g, name, tag.reduced ((float) size::widgetTagPadX * tagScale(), 0.0f), type::widgetTagPreview, colour::textStrong);

        // Handles: right edge, bottom edge, corner.
        const auto h = (float) size::handle;
        for (auto centre : { juce::Point<float> (r.getRight(), r.getCentreY()), juce::Point<float> (r.getCentreX(), r.getBottom()),
                             r.getBottomRight() })
        {
            const auto box = juce::Rectangle<float> (h, h).withCentre (centre);
            g.setColour (paint::c (colour::textStrong));
            g.fillRoundedRectangle (box, (float) size::handleRadius);
            g.setColour (paint::c (colour::handleBorder));
            g.drawRoundedRectangle (box.reduced (0.5f), (float) size::handleRadius, 1.0f);
        }
    }

    void setWidgets (std::vector<StageWidget> w)
    {
        widgets = std::move (w);

        if (selected >= (int) widgets.size())
            select (-1);

        repaint();
    }

    int getSelected() const noexcept { return juce::isPositiveAndBelow (selected, (int) widgets.size()) ? selected : -1; }
    const std::vector<StageWidget>& getWidgets() const noexcept { return widgets; }

    void select (int index)
    {
        if (index != selected)
        {
            selected = index;
            repaint();

            if (onSelectionChanged != nullptr)
                onSelectionChanged();
        }
    }

    std::function<void (const std::vector<StageWidget>&)> onPreview, onCommit;
    std::function<void (juce::Point<int> cell)> onAddAt;
    std::function<void (int index, bool moving)> onMoving;   // the original shows faint while it's dragged

    //==========================================================================
    // Drag and drop (V3.2-CHANGES §7): a widget dragged from the list, or moved
    // on the stage, lands where the drop box shows: snapped to the grid, on the
    // nearest free space of its size; with none, the box turns amber and
    // nothing changes.

    /** Where a widget would land with its top-left at `topLeft` (pixels):
        nothing when no free space of its size is left. `ignore` is the
        widget being moved (-1: a new one). */
    std::optional<StageWidget> landing (StageWidget w, juce::Point<float> topLeft, int ignore) const
    {
        w.x = juce::jlimit (0, juce::jmax (0, stageGridColumns - w.width), juce::roundToInt (topLeft.x / cellWidth()));
        w.y = juce::jlimit (0, juce::jmax (0, stageGridRows - w.height), juce::roundToInt (topLeft.y / cellHeight()));
        lastAsked = w;

        const auto taken = [&] (const StageWidget& c)
        {
            for (int i = 0; i < (int) widgets.size(); ++i)
            {
                const auto& o = widgets[(size_t) i];

                if (i != ignore && c.x < o.x + o.width && o.x < c.x + c.width && c.y < o.y + o.height && o.y < c.y + c.height)
                    return true;
            }

            return false;
        };

        if (! taken (w))
            return w;

        // The nearest free space of the same size (the closest top-left; ties: higher, then further left).
        std::optional<StageWidget> best;
        auto bestDistance = std::numeric_limits<int>::max();

        for (int y = 0; y + w.height <= stageGridRows; ++y)
        {
            for (int x = 0; x + w.width <= stageGridColumns; ++x)
            {
                auto c = w;
                c.x = x;
                c.y = y;
                const auto d = (x - w.x) * (x - w.x) + (y - w.y) * (y - w.y);

                if (d < bestDistance && ! taken (c))
                {
                    best = c;
                    bestDistance = d;
                }
            }
        }

        return best;
    }

    /** A new widget from the list (4 × 2 cells), the pointer at its centre. */
    static StageWidget droppedWidget (StageWidgetType type)
    {
        return newWidget (type, {});
    }

    juce::Point<float> newTopLeft (const StageWidget& w, juce::Point<int> pointer) const
    {
        return pointer.toFloat() - juce::Point<float> ((float) w.width * cellWidth(), (float) w.height * cellHeight()) * 0.5f;
    }

    /** The list's drag over the stage: shows where it would land. */
    void dragNewOver (StageWidgetType type, juce::Point<int> pointer)
    {
        const auto w = droppedWidget (type);
        const auto at = landing (w, newTopLeft (w, pointer), -1);
        showDropBox ("Drop: " + describe (type), at.value_or (lastAsked), ! at.has_value());
    }

    /** The list's drop: the widget to add (nothing when refused). */
    std::optional<StageWidget> dropNew (StageWidgetType type, juce::Point<int> pointer)
    {
        const auto w = droppedWidget (type);
        auto at = landing (w, newTopLeft (w, pointer), -1);
        hideDropBox();
        return at;
    }

    void hideDropBox()
    {
        dropBox.setVisible (false);
    }

    const kit::DropBox& getDropBox() const noexcept { return dropBox; }
    std::function<void()> onSelectionChanged;

    /** Changes the selected widget (the inspector and the right-click menu). */
    void changeSelected (std::function<void (std::vector<StageWidget>&, size_t index)> edit)
    {
        if (const auto index = getSelected(); index >= 0)
        {
            auto copy = widgets;
            edit (copy, (size_t) index);
            onCommit (copy);
        }
    }

    void duplicateSelected()
    {
        changeSelected ([] (auto& w, size_t i)
        {
            auto copy = w[i];
            copy.x += 1;
            copy.y += 1;
            w.push_back (clampToGrid (copy));
        });
    }

    void bringSelectedToFront()
    {
        changeSelected ([this] (auto& w, size_t i)
        {
            auto item = w[i];
            w.erase (w.begin() + (std::ptrdiff_t) i);
            w.push_back (item);
            selected = (int) w.size() - 1;   // it stays selected
        });
    }

    void removeSelected()
    {
        changeSelected ([] (auto& w, size_t i) { w.erase (w.begin() + (std::ptrdiff_t) i); });
        select (-1);
    }

    void setSelectedTextScale (float value)
    {
        changeSelected ([value] (auto& w, size_t i) { w[i].textScale = value; });
    }

    /** Next button and Panic button: "At rest" Outline, or Full colour (decided 19 Nov). */
    void setSelectedOutlineAtRest (bool outline)
    {
        changeSelected ([outline] (auto& w, size_t i) { w[i].outlineAtRest = outline; });
    }

    static bool hasAtRest (StageWidgetType type) noexcept
    {
        return type == StageWidgetType::nextButton || type == StageWidgetType::panicButton;
    }

    /** The "At rest" words (approved by Adrian, 19 Nov). */
    static const juce::StringArray& atRestNames()
    {
        static const juce::StringArray names { "Full colour", "Outline" };
        return names;
    }

    static const juce::StringArray& atRestTips()
    {
        static const juce::StringArray tips { "Filled with its colour all the time",
                                              "Dark with a coloured outline until it's pressed, so the cue and any warning stand out in a dark room" };
        return tips;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        select (widgetAt (e.getPosition()));
        mode = Mode::none;

        if (selected >= 0)
        {
            original = widgets[(size_t) selected];
            mode = modeAt (bounds (original), e.getPosition());
            grab = e.position - bounds (original).getPosition().toFloat();   // a move keeps the point it was grabbed at
            moveTo.reset();

            if (e.mods.isPopupMenu())
            {
                mode = Mode::none;
                showWidgetMenu();
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto i = widgetAt (e.getPosition());
        auto newCursor = juce::MouseCursor::NormalCursor;

        if (i >= 0)
        {
            const auto m = modeAt (bounds (widgets[(size_t) i]), e.getPosition());
            newCursor = m == Mode::resizeBoth   ? juce::MouseCursor::BottomRightCornerResizeCursor
                      : m == Mode::resizeWidth  ? juce::MouseCursor::LeftRightResizeCursor
                      : m == Mode::resizeHeight ? juce::MouseCursor::UpDownResizeCursor
                                                : juce::MouseCursor::DraggingHandCursor;
        }

        setMouseCursor (newCursor);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (selected < 0 || mode == Mode::none)
            return;

        if (mode == Mode::move)
        {
            // The original stays (faint); the drop box shows where it lands.
            if (! moving)
            {
                moving = true;

                if (onMoving != nullptr)
                    onMoving (selected, true);
            }

            moveTo = landing (original, e.position - grab, selected);
            showDropBox ("Move: " + describe (original.type), moveTo.value_or (lastAsked), ! moveTo.has_value());
            return;
        }

        const auto dx = juce::roundToInt ((float) e.getDistanceFromDragStartX() / cellWidth());
        const auto dy = juce::roundToInt ((float) e.getDistanceFromDragStartY() / cellHeight());
        auto w = original;

        if (mode == Mode::resizeWidth || mode == Mode::resizeBoth)       w.width += dx;
        if (mode == Mode::resizeHeight || mode == Mode::resizeBoth)      w.height += dy;

        // Resizing never pushes a widget off the grid: shrink it instead.
        if (mode != Mode::move)
        {
            w.width = juce::jlimit (1, stageGridColumns - w.x, w.width);
            w.height = juce::jlimit (1, stageGridRows - w.y, w.height);
        }

        w = clampToGrid (w);

        if (w != widgets[(size_t) selected])
        {
            widgets[(size_t) selected] = w;
            onPreview (widgets);
            repaint();
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (moving)
        {
            moving = false;
            hideDropBox();

            if (onMoving != nullptr)
                onMoving (selected, false);

            // Refused (no free space of its size): nothing moves.
            if (moveTo.has_value() && juce::isPositiveAndBelow (selected, (int) widgets.size()) && *moveTo != original)
            {
                auto copy = widgets;
                copy[(size_t) selected] = *moveTo;
                onCommit (copy);
            }

            moveTo.reset();
        }
        else if (mode != Mode::none && selected >= 0 && widgets[(size_t) selected] != original)
        {
            onCommit (widgets);
        }

        mode = Mode::none;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (widgetAt (e.getPosition()) < 0)
            onAddAt ({ juce::jlimit (0, stageGridColumns - 1, (int) ((float) e.x / cellWidth())),
                       juce::jlimit (0, stageGridRows - 1, (int) ((float) e.y / cellHeight())) });
    }

    void editText (int index)
    {
        if (! juce::isPositiveAndBelow (index, (int) widgets.size()))
            return;

        auto* window = new juce::AlertWindow ("Text", "What this widget says (several lines are fine).",
                                              juce::MessageBoxIconType::NoIcon, this);
        window->addTextEditor ("text", widgets[(size_t) index].text);
        window->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        juce::Component::SafePointer<Editor> safe (this);
        window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window, index] (int result)
        {
            if (safe == nullptr || result != 1 || ! juce::isPositiveAndBelow (index, (int) safe->widgets.size()))
                return;

            auto copy = safe->widgets;
            copy[(size_t) index].text = window->getTextEditorContents ("text");
            safe->onCommit (copy);
        }), true);
    }

    /** The text sizes of the menu and the inspector. */
    static const std::vector<std::pair<juce::String, float>>& textSizes()
    {
        static const std::vector<std::pair<juce::String, float>> sizes { { "Small", 0.7f }, { "Normal", 1.0f }, { "Large", 1.4f },
                                                                        { "Huge", 2.0f }, { "Biggest", 3.0f } };
        return sizes;
    }

private:
    enum class Mode { none, move, resizeWidth, resizeHeight, resizeBoth };

    static Mode modeAt (juce::Rectangle<int> r, juce::Point<int> p)
    {
        const auto nearRight = p.x > r.getRight() - size::handleGrab, nearBottom = p.y > r.getBottom() - size::handleGrab;
        return nearRight && nearBottom ? Mode::resizeBoth
             : nearRight               ? Mode::resizeWidth
             : nearBottom              ? Mode::resizeHeight
                                       : Mode::move;
    }

    float tagScale() const noexcept { return type::widgetTagPreview.px / type::widgetTag.px; }

    // A cell is (size + gap) / cells: the gap sits between widgets.
    float cellWidth() const  { return ((float) getWidth() + (float) gap) / (float) stageGridColumns; }
    float cellHeight() const { return ((float) getHeight() + (float) gap) / (float) stageGridRows; }

    juce::Rectangle<int> bounds (const StageWidget& w) const { return gridCell (getLocalBounds(), w, gap); }

    int widgetAt (juce::Point<int> p) const
    {
        for (int i = (int) widgets.size(); --i >= 0;)   // topmost first
            if (bounds (widgets[(size_t) i]).contains (p))
                return i;

        return -1;
    }

    void showWidgetMenu()
    {
        const auto index = selected;
        juce::Component::SafePointer<Editor> safe (this);

        juce::PopupMenu sizes;

        for (auto& [name, value] : textSizes())
            sizes.addItem (name, true, std::abs (widgets[(size_t) index].textScale - value) < 0.01f,
                           [safe, value = value] { if (safe != nullptr) safe->setSelectedTextScale (value); });

        juce::PopupMenu menu;
        menu.addSectionHeader (describe (widgets[(size_t) index].type));
        menu.addSubMenu ("Text size", sizes);

        if (hasAtRest (widgets[(size_t) index].type))
        {
            juce::PopupMenu atRest;

            for (int i = 0; i < atRestNames().size(); ++i)
                atRest.addItem (atRestNames()[i], true, widgets[(size_t) index].outlineAtRest == (i == 1),
                                [safe, outline = i == 1] { if (safe != nullptr) safe->setSelectedOutlineAtRest (outline); });

            menu.addSubMenu ("At rest", atRest);
        }

        if (widgets[(size_t) index].type == StageWidgetType::text)
            menu.addItem (juce::String (juce::CharPointer_UTF8 ("Edit text\xe2\x80\xa6")), [safe, index] { if (safe != nullptr) safe->editText (index); });

        menu.addItem ("Duplicate", [safe] { if (safe != nullptr) safe->duplicateSelected(); });
        menu.addItem ("Bring to front", [safe] { if (safe != nullptr) safe->bringSelectedToFront(); });
        menu.addSeparator();
        menu.addItem ("Remove", [safe] { if (safe != nullptr) safe->removeSelected(); });

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    void showDropBox (const juce::String& label, const StageWidget& at, bool refused)
    {
        dropBox.setLabel (label);
        dropBox.setRefused (refused);
        dropBox.setBounds (bounds (at));   // repaints only when the snapped place changes
        dropBox.setVisible (true);
        dropBox.toFront (false);
    }

    int gap;
    std::vector<StageWidget> widgets;
    StageWidget original;
    Mode mode = Mode::none;
    int selected = -1;
    bool moving = false;
    juce::Point<float> grab;
    std::optional<StageWidget> moveTo;
    mutable StageWidget lastAsked;   // the snapped place last asked for (where a refused box shows)
    kit::DropBox dropBox;
};

//==============================================================================
/** The stage preview: the window's shape at the preview scale, faint cell
    lines; the widgets and the editor sit on it. */
class StageView::Artboard final : public juce::Component
{
public:
    Artboard() { noFocus (*this); }

    juce::Rectangle<int> getGrid() const { return getLocalBounds().reduced (1 + size::artboardInset); }

    void setGap (int gapPx) { gap = gapPx; repaint(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (paint::c (colour::artboard));
        g.setColour (paint::c (colour::artboardBorder));
        g.drawRect (getLocalBounds());

        // Cell lines in the middle of the gaps.
        const auto grid = getGrid().toFloat();
        const auto cw = (grid.getWidth() + (float) gap) / (float) stageGridColumns;
        const auto ch = (grid.getHeight() + (float) gap) / (float) stageGridRows;
        g.setColour (paint::c (colour::gridLine));

        for (int c = 1; c < stageGridColumns; ++c)
            g.fillRect (juce::Rectangle<float> (std::round (grid.getX() + (float) c * cw - (float) gap * 0.5f), grid.getY(), 1.0f, grid.getHeight()));

        for (int r = 1; r < stageGridRows; ++r)
            g.fillRect (juce::Rectangle<float> (grid.getX(), std::round (grid.getY() + (float) r * ch - (float) gap * 0.5f), grid.getWidth(), 1.0f));
    }

private:
    int gap = size::gap;
};

//==============================================================================
/** "+ Widget": every widget type in four groups. A click adds one at the
    first free place (SCREENS.md §6); a drag puts it where it's dropped on
    the stage (V3.2-CHANGES §7): each row has a 6-dot grip on the right. */
class StageView::WidgetPanel final : public juce::Component, public juce::TooltipClient
{
public:
    WidgetPanel()
    {
        noFocus (*this);
        using T = StageWidgetType;
        const std::pair<const char*, std::vector<std::pair<T, const char*>>> groups[] = {
            { "Show",    { { T::currentCue, "CC" }, { T::nextCue, "NC" }, { T::patchName, "P" }, { T::cueNote, "N" },
                           { T::setList, "SL" }, { T::text, "TX" } } },
            { "Play",    { { T::nextButton, ">" }, { T::previousButton, "<" }, { T::stomps, "SW" }, { T::pedals, "EX" } } },
            { "Monitor", { { T::meters, "LM" }, { T::outputs, "OU" }, { T::health, "SH" }, { T::clock, "CL" }, { T::tuner, "TU" } } },
            { "Safety",  { { T::panicButton, "!" }, { T::lockButton, "LK" } } },
        };

        for (auto& [group, types] : groups)
        {
            rows.push_back ({ true, T::text, paint::caps (type::widgetGroup, group), {} });

            for (auto& [t, chip] : types)
                rows.push_back ({ false, t, describe (t), chip });
        }
    }

    std::function<void (StageWidgetType)> onAdd;

    /** A row dragged out of the list: where the pointer is (screen), and whether it was let go there. */
    std::function<void (StageWidgetType, juce::Point<int> screen, bool released)> onDrag;

    /** The picture of the dragged row (owned by the view that spans the list and the stage). */
    kit::DragImage* dragImage = nullptr;

    juce::String getTooltip() override
    {
        return hovered >= 0 ? juce::String ("Drag onto the stage, or click to add it at the first free place") : juce::String();
    }

    /** The middle of the row for a widget type (tests). */
    juce::Point<int> rowCentre (StageWidgetType t) const
    {
        for (int i = 0; i < (int) rows.size(); ++i)
            if (! rows[(size_t) i].group && rows[(size_t) i].type == t)
                return rowBounds (i).getCentre();

        return {};
    }

    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto& row = rows[(size_t) i];
            const auto r = rowBounds (i).toFloat();

            if (row.group)
            {
                paint::text (g, row.name, r.withTrimmedLeft ((float) (size::widgetGroupX - size::widgetListPadX)), type::widgetGroup,
                             colour::textDim);
                continue;
            }

            if (i == hovered)
            {
                g.setColour (paint::c (colour::rowHover));
                g.fillRoundedRectangle (r, (float) size::rowRadius);
            }

            const auto chip = juce::Rectangle<float> ((float) (size::widgetChipX - size::widgetListPadX), 0.0f,
                                                      (float) size::widgetChipW, (float) size::widgetChipH)
                                  .withCentre ({ (float) (size::widgetChipX - size::widgetListPadX) + (float) size::widgetChipW * 0.5f, r.getCentreY() });
            g.setColour (paint::c (colour::iconChipFill));
            g.fillRoundedRectangle (chip, (float) size::widgetChipRadius);
            g.setColour (paint::c (colour::iconChipBorder));
            g.drawRoundedRectangle (chip.reduced (0.5f), (float) size::widgetChipRadius, 1.0f);

            if (row.chip == ">" || row.chip == "<")   // ▸ ◂ are drawn, not typed
                drawIcon (g, row.chip == ">" ? Icon::triangleRight : Icon::triangleLeft,
                          chip.withSizeKeepingCentre (type::widgetChip.px, type::widgetChip.px), paint::c (colour::iconChipText));
            else
                paint::text (g, row.chip, chip, type::widgetChip, colour::iconChipText, juce::Justification::centred);

            paint::text (g, row.name, r.withTrimmedLeft ((float) (size::widgetNameX - size::widgetListPadX)), type::body, colour::textRow);

            // The grip: 2 × 3 dots, 4 px apart.
            const auto grip = juce::Rectangle<float> ((float) size::gripW, (float) size::gripH)
                                  .withPosition (r.getRight() - (float) (size::gripPadRight + size::gripW), r.getCentreY() - (float) size::gripH * 0.5f);
            g.setColour (paint::c (colour::gripDots));

            for (int dot = 0; dot < 6; ++dot)
                g.fillEllipse (grip.getX() + 1.0f + (float) (dot % 2) * 4.0f, grip.getY() + 1.0f + (float) (dot / 2) * 4.0f, 2.0f, 2.0f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override  { setHovered (rowAt (e.y)); }
    void mouseExit (const juce::MouseEvent&) override    { setHovered (-1); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        pressed = rowAt (e.y);
        dragging = false;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (pressed < 0 || ! e.mouseWasDraggedSinceMouseDown())
            return;

        if (! dragging && dragImage != nullptr)
            dragImage->start (*this, rowBounds (pressed), e.getMouseDownPosition());

        dragging = true;

        if (dragImage != nullptr)
            dragImage->moveTo (e.getScreenPosition());

        if (onDrag != nullptr)
            onDrag (rows[(size_t) pressed].type, e.getScreenPosition(), false);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto row = pressed;
        pressed = -1;

        if (dragging)
        {
            dragging = false;

            if (dragImage != nullptr)
                dragImage->stop();

            if (row >= 0 && onDrag != nullptr)
                onDrag (rows[(size_t) row].type, e.getScreenPosition(), true);

            return;
        }

        const auto i = rowAt (e.y);

        if (i >= 0 && onAdd != nullptr && getLocalBounds().contains (e.getPosition()))
            onAdd (rows[(size_t) i].type);
    }

private:
    struct Row { bool group; StageWidgetType type; juce::String name, chip; };

    juce::Rectangle<int> rowBounds (int index) const
    {
        auto y = size::widgetListTop;

        for (int i = 0; i < index; ++i)
            y += rows[(size_t) i].group ? size::widgetGroupH : size::widgetRowH;

        return { 0, y, getWidth(), rows[(size_t) index].group ? size::widgetGroupH : size::widgetRowH };
    }

    int rowAt (int y) const
    {
        for (int i = 0; i < (int) rows.size(); ++i)
            if (! rows[(size_t) i].group && rowBounds (i).contains (0, y))
                return i;

        return -1;
    }

    void setHovered (int i)
    {
        if (i != hovered)
        {
            hovered = i;
            setMouseCursor (i >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);   // grab: drag it, or click
            repaint();
        }
    }

    std::vector<Row> rows;
    int hovered = -1, pressed = -1;
    bool dragging = false;
};

//==============================================================================
/** The selected widget's options (SCREENS.md §6): the same as its
    right-click menu, plus two notes at the bottom. */
class StageView::LayoutInspector final : public juce::Component
{
public:
    explicit LayoutInspector (std::function<Editor*()> e) : editorOf (std::move (e))
    {
        juce::StringArray names;

        for (auto& [name, value] : Editor::textSizes())
            names.add (name);

        sizes.setSegments (names);
        sizes.setTitle ("Text size");
        sizes.onClick = [this] (int index)
        {
            if (auto* editor = editorOf(); editor != nullptr && juce::isPositiveAndBelow (index, (int) Editor::textSizes().size()))
                editor->setSelectedTextScale (Editor::textSizes()[(size_t) index].second);
        };

        atRest.setSegments (Editor::atRestNames());
        atRest.setTitle ("At rest");

        for (int i = 0; i < atRest.getNumSegments(); ++i)
            atRest.getSegmentButton (i)->setTooltip (Editor::atRestTips()[i]);

        atRest.onClick = [this] (int index)
        {
            if (auto* editor = editorOf())
                editor->setSelectedOutlineAtRest (index == 1);
        };
        addChildComponent (atRest);

        editTextButton.onClick = [this] { if (auto* editor = editorOf()) editor->editText (editor->getSelected()); };
        duplicateButton.onClick = [this] { if (auto* editor = editorOf()) editor->duplicateSelected(); };
        frontButton.onClick = [this] { if (auto* editor = editorOf()) editor->bringSelectedToFront(); };
        setVariant (removeButton, Variant::danger);
        removeButton.onClick = [this] { if (auto* editor = editorOf()) editor->removeSelected(); };

        for (auto* c : std::initializer_list<juce::Component*> { &sizes, &editTextButton, &duplicateButton, &frontButton, &removeButton })
        {
            noFocus (*c);
            addAndMakeVisible (c);
        }

        for (int i = 0; i < sizes.getNumSegments(); ++i)
            noFocus (*sizes.getSegmentButton (i));

        noFocus (atRest);

        for (int i = 0; i < atRest.getNumSegments(); ++i)
            noFocus (*atRest.getSegmentButton (i));

        notes = { "Widgets snap to the 24 " + juce::String (juce::CharPointer_UTF8 ("\xc3\x97")) + " 16 grid and scale with the window, "
                  "so one layout works on a laptop and on a big monitor.",
                  "Same options as the right-click menu. Shows while a widget is selected; hide it with Inspector (I) in the top bar." };
    }

    void refresh (const StageWidget& w)
    {
        int index = -1;

        for (int i = 0; i < (int) Editor::textSizes().size(); ++i)
            if (std::abs (Editor::textSizes()[(size_t) i].second - w.textScale) < 0.01f)
                index = i;

        sizes.setSelected (index);
        const auto isText = w.type == StageWidgetType::text;
        editTextButton.setButtonText (isText ? juce::String (juce::CharPointer_UTF8 ("Edit text\xe2\x80\xa6")) : juce::String (juce::CharPointer_UTF8 ("Edit text\xe2\x80\xa6 (Text widget only)")));
        editTextButton.setEnabled (isText);

        // "At rest", for Next button and Panic button only.
        const auto showAtRest = Editor::hasAtRest (w.type);
        atRest.setSelected (w.outlineAtRest ? 1 : 0);

        if (showAtRest != atRest.isVisible())
        {
            atRest.setVisible (showAtRest);
            resized();
            repaint();
        }
    }

    kit::SegmentedControl& getAtRest() noexcept { return atRest; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (size::layoutInspectorPad);
        const auto buttonH = size::buttonHeight + size::buttonDrop;
        labelBox = r.removeFromTop (juce::roundToInt (lineOf (font (type::label)))).toFloat();
        r.removeFromTop (size::layoutLabelGap);
        sizes.setBounds (r.removeFromTop (size::buttonHeight + 2));
        r.removeFromTop (size::layoutButtonGap);

        if (atRest.isVisible())
        {
            atRestLabel = r.removeFromTop (juce::roundToInt (lineOf (font (type::label)))).toFloat();
            r.removeFromTop (size::layoutLabelGap);
            atRest.setBounds (r.removeFromTop (size::buttonHeight + 2));
            r.removeFromTop (size::layoutButtonGap);
            atRestNote = r.removeFromTop (2 * juce::roundToInt (lineOf (font (type::layoutNote)))).toFloat();
            r.removeFromTop (size::layoutButtonGap);
        }

        editTextButton.setBounds (r.removeFromTop (buttonH));
        r.removeFromTop (size::layoutButtonGap - size::buttonDrop);
        auto row = r.removeFromTop (buttonH);
        duplicateButton.setBounds (row.removeFromLeft ((row.getWidth() - size::layoutHalfGap) / 2));
        row.removeFromLeft (size::layoutHalfGap);
        frontButton.setBounds (row);
        r.removeFromTop (size::layoutButtonGap - size::buttonDrop);
        removeButton.setBounds (r.removeFromTop (buttonH));

        notesBox = getLocalBounds().removeFromBottom (size::layoutNotesH).toFloat();
    }

    void paint (juce::Graphics& g) override
    {
        paint::text (g, "Text size", labelBox, type::label, colour::textTertiary);

        if (atRest.isVisible())
        {
            paint::text (g, "At rest", atRestLabel, type::label, colour::textTertiary);
            g.setColour (paint::c (colour::textTertiary));
            g.setFont (font (type::layoutNote));
            g.drawFittedText ("Outline keeps the stage dark until you press it. Pressed, it always lights fully.", atRestNote.toNearestInt(),
                              juce::Justification::topLeft, 2, 1.0f);
        }

        // The notes, under a line, at the bottom.
        g.setColour (paint::c (colour::paneHeaderLine));
        paint::hline (g, notesBox.getX(), notesBox.getY(), notesBox.getWidth());
        auto r = notesBox.reduced ((float) size::layoutInspectorPad);
        const auto noteH = (r.getHeight() - (float) size::layoutNoteGap) / (float) notes.size();
        g.setColour (paint::c (colour::textTertiary));
        g.setFont (font (type::layoutNote));

        for (auto& note : notes)
        {
            const auto box = r.removeFromTop (noteH);
            g.drawFittedText (note, box.toNearestInt(), juce::Justification::topLeft,
                              juce::jmax (1, (int) (box.getHeight() / lineOf (font (type::layoutNote)))), 1.0f);
            r.removeFromTop ((float) size::layoutNoteGap);
        }
    }

private:
    std::function<Editor*()> editorOf;
    kit::SegmentedControl sizes, atRest;
    juce::Rectangle<float> atRestLabel, atRestNote;
    juce::TextButton editTextButton { juce::String (juce::CharPointer_UTF8 ("Edit text\xe2\x80\xa6")) }, duplicateButton { "Duplicate" }, frontButton { "Bring to front" },
                     removeButton { "Remove" };
    juce::StringArray notes;
    juce::Rectangle<float> labelBox, notesBox;
};

//==============================================================================
StageView::StageView (AudioEngine& e, ShowSession& s) : engine (e), session (s)
{
    noFocus (*this);
    setOpaque (true);

    // Toolbar
    addAndMakeVisible (toolbar);
    layoutName = std::make_unique<Caption> (type::layoutName);
    hint = std::make_unique<Caption> (type::layoutHint);
    miniMeters = std::make_unique<MiniMeters>();

    struct Separator final : juce::Component
    {
        void paint (juce::Graphics& g) override { g.fillAll (paint::c (colour::buttonBorder)); }
    };

    separator = std::make_unique<Separator>();

    modeSwitch.setSegments ({ "Stage", "Edit", "Layout" });
    modeSwitch.setTooltips ({ {}, "Back to editing patches and the set list", "Move, resize, add and remove what this screen shows" });
    modeSwitch.setTitle ("Mode");
    modeSwitch.setSelected (0);
    modeSwitch.onClick = [this] (int index)
    {
        if (! locked)
        {
            if (index == 0 && editing)
                setEditingLayout (false);
            else if (index == 1 && onLeave != nullptr)
                onLeave();
            else if (index == 2 && ! editing)
                setEditingLayout (true);
        }

        modeSwitch.setSelected (editing ? 2 : 0);
    };

    setButtonIcon (lockButton, Icon::lock, (float) size::iconSize + 1.0f, false);
    lockButton.setTooltip ("Lock the screen so nothing changes by accident (footswitches keep working)");
    lockButton.onClick = [this] { if (! locked) setLocked (true); };
    lockButton.onStateChange = [this]
    {
        if (! locked)
            return;

        if (lockButton.isDown())
            beginUnlockPress();
        else
            endUnlockPress();
    };

    // Tuner: hold to open (a brush mustn't mute the show), a tap closes it (audit S3).
    tunerButton.setTooltip ("Tuner: hold to open, tap to close (T)");
    tunerButton.onStateChange = [this]
    {
        if (tunerButton.isDown())
            beginTunerHold();
        else
            endTunerHold();
    };
    tunerButton.onClick = [this]
    {
        if (tunerOpenedByHold)
            tunerOpenedByHold = false;   // the release after the hold that opened it
        else if (engine.isTunerOpen())
            engine.setTunerOpen (false);
    };

    for (auto* b : std::initializer_list<juce::TextButton*> { &tunerButton, &muteButton })
        b->getProperties().set ("encoreStageToolbar", true);

    setVariant (muteButton, Variant::muted);
    muteButton.onClick = [this] { engine.setMuted (! engine.isMuted()); };

    // Layout editor toolbar (§6)
    layoutsButton.onClick = [this] { showLayoutMenu(); };
    setButtonIcon (layoutsButton, Icon::chevronDown, (float) size::fieldChevron, true);
    setVariant (addWidgetButton, Variant::primary);
    addWidgetButton.onClick = [this] { addWidgetCell = nextFreeCell(); showAddWidgetMenu(); };
    setVariant (doneButton, Variant::primary);
    doneButton.onClick = [this] { setEditingLayout (false); };
    setButtonIcon (inspectorButton, Icon::sidebarRight, (float) size::inspectorToggleIcon, false);
    inspectorButton.setTooltip ("Show or hide the widget inspector (I)");
    inspectorButton.onClick = [this] { setLayoutInspectorShown (! inspectorShown); };
    hint->setText ("Drag to move, drag the edges to resize, right-click for options, double-click empty space to add");

    for (auto* c : std::initializer_list<juce::Component*> { &modeSwitch, layoutName.get(), &statusBar, miniMeters.get(), &lockButton,
                                                             &tunerButton, &muteButton, &layoutsButton, &addWidgetButton,
                                                             &doneButton, &inspectorButton, hint.get(), separator.get() })
    {
        noFocus (*c);
        toolbar.addAndMakeVisible (c);
    }

    for (int i = 0; i < modeSwitch.getNumSegments(); ++i)
        noFocus (*modeSwitch.getSegmentButton (i));

    // Strips
    mutedBar.setText (juce::String (juce::CharPointer_UTF8 ("Output muted \xe2\x80\x94 click to go live")));
    mutedBar.onClick = [this] { if (! locked) engine.setMuted (false); };

    for (auto* bar : { &lostBar, &noticeBar, &mutedBar })
    {
        noFocus (*bar);
        addChildComponent (bar);
    }

    stageHelp = "Lock: Ctrl+L" + middot() + "hold the lock 1 s to unlock" + middot() + "F11 full screen";

    // Layout editor panes (shown while editing)
    widgetPane.setHeader ("+ Widget", "drag onto the stage");
    canvasPane.setFill (colour::canvasPane);
    inspectorPane.setHeaderRightColour (colour::accent);
    widgetPanel = std::make_unique<WidgetPanel>();
    widgetPanel->onAdd = [this] (StageWidgetType type) { addWidgetAtFreeCell (type); };
    widgetPanel->onDrag = [this] (StageWidgetType type, juce::Point<int> screen, bool released)
    {
        if (editor == nullptr)
            return;

        const auto p = editor->getLocalPoint (nullptr, screen);

        // Over the stage the drop box shows where it lands; elsewhere the row's picture shows what's dragged.
        dragImage.setVisible (dragImage.isDragging() && ! released && ! editor->getLocalBounds().contains (p));

        if (! editor->getLocalBounds().contains (p))
        {
            editor->hideDropBox();   // off the stage: let go there and nothing happens
            return;
        }

        if (! released)
        {
            editor->dragNewOver (type, p);
            return;
        }

        if (const auto w = editor->dropNew (type, p))
        {
            auto list = current.widgets;
            list.push_back (*w);
            editor->select ((int) list.size() - 1);   // the new one is selected
            commitWidgets (list);
        }
    };
    widgetPane.addAndMakeVisible (*widgetPanel);
    widgetPanel->dragImage = &dragImage;
    addChildComponent (dragImage);
    artboard = std::make_unique<Artboard>();
    canvasPane.addAndMakeVisible (*artboard);
    layoutInspector = std::make_unique<LayoutInspector> ([this] { return editor.get(); });
    inspectorPane.addAndMakeVisible (*layoutInspector);

    for (auto* pane : { &widgetPane, &canvasPane, &inspectorPane })
    {
        noFocus (*pane);
        addChildComponent (pane);
    }

    noFocus (tunerOverlay);
    tunerOverlay.onClick = [this] { if (! locked) engine.setTunerOpen (false); };
    addChildComponent (tunerOverlay);

    setLocked (false);
    setEditingLayout (false);
}

StageView::~StageView() = default;

//==============================================================================
const StageLayout& StageView::shownLayout() const
{
    if (editing)
    {
        if (const auto* layout = session.getStage().findLayout (editingLayoutId))
            return *layout;
    }

    return session.getLayoutForCue (session.getCurrentCue());
}

bool StageView::layoutHas (StageWidgetType type) const
{
    return std::any_of (current.widgets.begin(), current.widgets.end(),
                        [type] (const StageWidget& w) { return w.type == type; });
}

int StageView::stripHeight (const kit::NoticeBar& bar) const
{
    return &bar == &mutedBar ? size::mutedBanner : size::stageBanner + 1;   // banners have a line under them
}

juce::Rectangle<int> StageView::getGridArea() const
{
    if (editing)
        return artboard->getGrid();   // in the artboard's coordinates

    auto area = getLocalBounds();
    area.removeFromTop (size::toolbarStage + 1);

    for (auto* bar : { &lostBar, &noticeBar, &mutedBar })
        if (bar->isVisible())
            area.removeFromTop (stripHeight (*bar));

    area.removeFromBottom (size::stageFooter + 1);
    return area.reduced (size::stageGridPad);
}

juce::Rectangle<int> StageView::cellBounds (const StageWidget& w) const
{
    return gridCell (getGridArea(), w, getGap());
}

float StageView::getChromeScale() const noexcept
{
    // Name tags: 8.5 px on the artboard, else as the board (bigger on big screens).
    return editing ? type::widgetTagPreview.px / type::widgetTag.px : juce::jmax (1.0f, contentScale);
}

int StageView::getGap() const noexcept
{
    return editing ? juce::jmax (1, (int) ((float) size::gap * contentScale)) : size::gap;
}

juce::Component& StageView::widgetParent()
{
    return editing ? static_cast<juce::Component&> (*artboard) : static_cast<juce::Component&> (*this);
}

void StageView::rebuildWidgets()
{
    widgets.clear();

    for (auto& spec : current.widgets)
    {
        auto* widget = widgets.add (new Widget (*this, spec));
        widget->setInterceptsMouseClicks (! editing, ! editing);
        widgetParent().addAndMakeVisible (widget);
    }

    if (editor != nullptr)
    {
        editor->setWidgets (current.widgets);
        editor->toFront (false);
    }

    tunerOverlay.toFront (false);
    layoutWidgets();
    refreshToolbar();
    selectionChanged();
    update (last);
}

juce::Point<int> StageView::nextFreeCell() const
{
    // The first cell, row by row, that no widget covers.
    for (int y = 0; y < stageGridRows; ++y)
        for (int x = 0; x < stageGridColumns; ++x)
            if (std::none_of (current.widgets.begin(), current.widgets.end(), [x, y] (const StageWidget& w)
                              { return x >= w.x && x < w.x + w.width && y >= w.y && y < w.y + w.height; }))
                return { x, y };

    return {};
}

void StageView::addWidgetAtFreeCell (StageWidgetType type)
{
    // The first place, row by row, where the whole widget fits on free cells;
    // with none, nothing is added (decided 19 Nov: never on top of another).
    auto added = clampToGrid (newWidget (type, nextFreeCell()));
    bool placed = false;
    const auto fits = [this] (const StageWidget& c)
    {
        return std::none_of (current.widgets.begin(), current.widgets.end(), [&c] (const StageWidget& o)
                             { return c.x < o.x + o.width && o.x < c.x + c.width && c.y < o.y + o.height && o.y < c.y + c.height; });
    };

    for (int y = 0, found = 0; ! found && y + added.height <= stageGridRows; ++y)
    {
        for (int x = 0; x + added.width <= stageGridColumns; ++x)
        {
            auto c = added;
            c.x = x;
            c.y = y;

            if (fits (c))
            {
                added = c;
                found = 1;
                placed = true;
                break;
            }
        }
    }

    if (! placed)
        return;

    auto list = current.widgets;
    list.push_back (added);

    if (editor != nullptr)
        editor->select ((int) list.size() - 1);   // the new one is selected

    commitWidgets (list);
}

void StageView::selectionChanged()
{
    if (! editing || editor == nullptr)
        return;

    const auto index = editor->getSelected();
    const auto* w = index >= 0 ? &editor->getWidgets()[(size_t) index] : nullptr;

    if (w != nullptr)
    {
        inspectorPane.setHeader ("Widget" + middot() + describe (w->type), "selected");
        layoutInspector->refresh (*w);
    }

    if (inspectorPane.isVisible() != (w != nullptr && inspectorShown))
        resized();

    refreshFooter (last);
}

juce::Component* StageView::getLayoutWidgetList() const noexcept { return widgetPanel.get(); }
juce::Component* StageView::getLayoutSurface() const noexcept    { return editor.get(); }
juce::Point<int> StageView::getLayoutListRow (StageWidgetType t) const { return widgetPanel->rowCentre (t); }
const juce::Component* StageView::getLayoutDropBox() const noexcept { return editor != nullptr ? &editor->getDropBox() : nullptr; }
juce::String StageView::getLayoutDropText() const { return editor != nullptr ? editor->getDropBox().getLabel() : juce::String(); }
bool StageView::isLayoutDropRefused() const noexcept { return editor != nullptr && editor->getDropBox().isRefused(); }
int StageView::getSelectedLayoutWidget() const noexcept { return editor != nullptr ? editor->getSelected() : -1; }
kit::SegmentedControl* StageView::getLayoutAtRest() const noexcept { return layoutInspector != nullptr ? &layoutInspector->getAtRest() : nullptr; }

float StageView::getShownWidgetAlpha (int index) const noexcept
{
    return juce::isPositiveAndBelow (index, widgets.size()) ? widgets[index]->getAlpha() : 0.0f;
}

void StageView::selectLayoutWidget (int index)
{
    if (editor != nullptr)
        editor->select (juce::isPositiveAndBelow (index, (int) current.widgets.size()) ? index : -1);
}

void StageView::setLayoutInspectorShown (bool shouldShow)
{
    if (inspectorShown == shouldShow)
        return;

    inspectorShown = shouldShow;
    inspectorButton.setToggleState (inspectorShown, juce::dontSendNotification);

    if (onLayoutInspectorChanged != nullptr)
        onLayoutInspectorChanged (inspectorShown);

    resized();
}

void StageView::layoutWidgets()
{
    for (auto* widget : widgets)
        widget->setBounds (cellBounds (widget->spec));
}

void StageView::commitWidgets (std::vector<StageWidget> newWidgets)
{
    if (editingLayoutId.isEmpty())
        editingLayoutId = shownLayout().id;

    session.setLayoutWidgets (editingLayoutId, std::move (newWidgets));
    current = shownLayout();
    rebuildWidgets();
}

//==============================================================================
void StageView::update (const StageSnapshot& snapshot)
{
    last = snapshot;

    // Overruns in the last 10 s turn the health widget amber.
    if (snapshot.overruns != lastOverruns)
    {
        lastOverruns = snapshot.overruns;
        lastOverrunTime = juce::Time::getMillisecondCounter();
    }

    recentOverrun = lastOverrunTime != 0 && juce::Time::getMillisecondCounter() - lastOverrunTime < 10000;

    // The layout follows the cue (unless it's being edited).
    if (const auto& layout = shownLayout(); ! (layout == current))
    {
        current = layout;
        rebuildWidgets();
        return;   // rebuildWidgets() updates them
    }

    if (locked && unlockPressStart != 0 && juce::Time::getMillisecondCounter() - unlockPressStart >= unlockHoldMs)
    {
        unlockPressStart = 0;
        setLocked (false);
    }

    if (armedCue >= 0 && juce::Time::getMillisecondCounter() - armedAt >= armedCueMs)
        armedCue = -1;   // a tap that wasn't followed: back to normal

    if (tunerPressStart != 0 && juce::Time::getMillisecondCounter() - tunerPressStart >= tunerHoldMs)
    {
        tunerPressStart = 0;

        if (! engine.isTunerOpen() && ! locked)
        {
            engine.setTunerOpen (true);
            tunerOpenedByHold = true;
        }
    }

    refreshStrips (snapshot);

    for (auto* widget : widgets)
        widget->update (snapshot);

    // The tuner covers the grid when the layout has no tuner of its own.
    const auto overlay = engine.isTunerOpen() && ! layoutHas (StageWidgetType::tuner) && ! editing;

    if (overlay != tunerOverlay.isVisible())
        tunerOverlay.setVisible (overlay);

    if (overlay)
        tunerOverlay.setReading (snapshot.tuner, engine.getTunerMutes(), engine.getTuner().getReferencePitch());

    refreshToolbar();
    refreshFooter (snapshot);
    lostBar.advance();
}

void StageView::refreshStrips (const StageSnapshot& snapshot)
{
    const auto lost = snapshot.audioProblem.isNotEmpty();
    auto changed = false;

    const auto show = [&changed] (kit::NoticeBar& bar, bool visible)
    {
        if (bar.isVisible() != visible)
        {
            bar.setVisible (visible);
            changed = true;
        }
    };

    if (lost)
    {
        const auto cues = session.getCues();
        const auto index = session.getCurrentCue();
        juce::String staying;

        if (juce::isPositiveAndBelow (index, (int) cues.size()))
            staying = "Staying on " + session.getWords().item + " "
                      + (cues[(size_t) index]->number.isNotEmpty() ? cues[(size_t) index]->number : juce::String (index + 1)) + middot();

        lostBar.setText (snapshot.audioProblem, staying + "retrying every second" + middot() + "check the cable");
    }

    show (lostBar, lost);
    noticeBar.setText (snapshot.notice);
    show (noticeBar, snapshot.notice.isNotEmpty());
    show (mutedBar, engine.isMuted() && ! editing);   // the layout editor has no Mute; Stage shows it again

    if (changed)
        resized();
}

void StageView::refreshToolbar()
{
    // LCD: the item's number and word, its name and section path.
    const auto& words = session.getWords();
    const auto cues = session.getCues();
    const auto index = session.getCurrentCue();
    const auto* cue = juce::isPositiveAndBelow (index, (int) cues.size()) ? cues[(size_t) index] : nullptr;
    const auto* chain = engine.getChain();
    const auto dash = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
    const auto name = cue != nullptr ? cue->name : ! cues.empty() ? juce::String ("Ready") : (chain != nullptr ? chain->label : dash);
    const auto number = cue != nullptr ? (cue->number.isNotEmpty() ? cue->number : juce::String (index + 1)) : dash;

    const auto lcdWidth = statusBar.getIdealWidth();
    statusBar.setItems ({ { number, words.item, 0 }, { name, session.getSectionPath (index), size::lcdMinPatchStage, size::lcdNameMaxW } });

    const auto oldName = layoutName->getIdealWidth();
    layoutName->setText (juce::String (juce::CharPointer_UTF8 ("Layout \xe2\x80\x9c")) + current.name + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9d")));

    miniMeters->setValues (juce::roundToInt (last.cpu * 100.0), last.overruns);

    const auto muted = engine.isMuted();

    if (muteButton.getToggleState() != muted)
    {
        muteButton.setToggleState (muted, juce::dontSendNotification);
        muteButton.setButtonText (muted ? "Muted" : "Mute");
    }

    tunerButton.setToggleState (engine.isTunerOpen(), juce::dontSendNotification);

    const auto lockText = locked ? "LOCKED: " + unlockProgressText() : juce::String();

    if (lockButton.getButtonText() != lockText)
        lockButton.setButtonText (lockText);

    // The lock button sits in the toolbar when the layout has no Lock widget, and while locked.
    const auto lockShown = ! editing && (locked || ! layoutHas (StageWidgetType::lockButton));

    if (statusBar.getIdealWidth() != lcdWidth || layoutName->getIdealWidth() != oldName || lockButton.isVisible() != lockShown)
        layoutToolbar();
}

void StageView::refreshFooter (const StageSnapshot& snapshot)
{
    // Stage: device line, footswitch ... keys (§3.4). Layout editor: the
    // widget count, the selection ... "Changes save with the show" (§6).
    auto alert = snapshot.audioProblem.isNotEmpty();
    juce::String left = snapshot.deviceLine, middle = snapshot.footswitch, right = stageHelp;

    if (editing)
    {
        const auto count = (int) current.widgets.size();
        const auto selected = editor != nullptr ? editor->getSelected() : -1;
        left = juce::String (count) + (count == 1 ? " widget" : " widgets") + middot() + juce::String (stageGridColumns) + " "
               + juce::String (juce::CharPointer_UTF8 ("\xc3\x97")) + " " + juce::String (stageGridRows) + " grid";
        middle = selected >= 0 ? "Selected: " + describe (editor->getWidgets()[(size_t) selected].type) : juce::String();
        right = "Changes save with the show";
        alert = false;
    }

    if (left == footerDevice && middle == footerFootswitch && right == footerHelp && alert == footerAlert && ! footerHelpBox.isEmpty())
        return;

    footerDevice = left;
    footerFootswitch = middle;
    footerHelp = right;
    footerAlert = alert;

    auto row = getLocalBounds().removeFromBottom (size::stageFooter).toFloat().reduced ((float) size::stageFooterPadX, 0.0f);
    const auto helpW = juce::jmin (row.getWidth() * 0.5f, textWidth (font (type::stageFooter), footerHelp) + 1.0f);
    footerHelpBox = row.removeFromRight (helpW);
    row.removeFromRight ((float) size::stageFooterGap);
    const auto deviceW = juce::jmin (row.getWidth(), textWidth (font (alert ? type::stageFooterAlert : type::stageFooter), footerDevice) + 1.0f);
    footerDeviceBox = row.removeFromLeft (deviceW);
    row.removeFromLeft (deviceW > 0.0f ? (float) size::stageFooterGap : 0.0f);
    footerFootswitchBox = row;
    repaint (getLocalBounds().removeFromBottom (size::stageFooter + 1));
}

void StageView::setLocked (bool shouldLock)
{
    locked = shouldLock;
    unlockPressStart = 0;

    if (locked && editing)
        setEditingLayout (false);

    // Locked: everything in the toolbar but the lock itself is off.
    for (auto* c : std::initializer_list<juce::Component*> { &modeSwitch, &tunerButton, &muteButton })
        c->setEnabled (! locked);

    setVariant (lockButton, locked ? Variant::danger : Variant::standard);
    setButtonIcon (lockButton, Icon::lock, (float) size::iconSize + 1.0f, false);

    for (auto* widget : widgets)
        widget->update (last);

    refreshToolbar();
    resized();
}

void StageView::HoldButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    getLookAndFeel().drawButtonBackground (g, *this, findColour (getToggleState() ? buttonOnColourId : buttonColourId), highlighted, down);

    // "Tuner" over "hold", centred together.
    const auto mainFont = font (type::stageToolbarButton), subFont = font (type::stageToolbarSub);
    const auto w = (float) getWidth();
    const auto y = ((float) getHeight() - lineOf (mainFont) - lineOf (subFont)) * 0.5f;
    const auto alpha = isEnabled() ? 1.0f : state::disabledAlpha;
    g.setColour (paint::c (getToggleState() ? colour::textStrong : colour::text).withMultipliedAlpha (alpha));
    g.setFont (mainFont);
    g.drawText (getButtonText(), juce::Rectangle<float> (0.0f, y, w, lineOf (mainFont)), juce::Justification::centred, false);
    g.setColour (paint::c (colour::textTertiary).withMultipliedAlpha (alpha));
    g.setFont (subFont);
    g.drawText (subText, juce::Rectangle<float> (0.0f, y + lineOf (mainFont), w, lineOf (subFont)), juce::Justification::centred, false);
}

void StageView::beginUnlockPress()  { if (locked) unlockPressStart = juce::jmax (1u, juce::Time::getMillisecondCounter()); }
void StageView::tapCue (int index)
{
    // The cue playing: nothing to do. Another: the first tap arms it for 2 s, a second tap goes.
    if (index == armedCue && juce::Time::getMillisecondCounter() - armedAt < armedCueMs)
    {
        armedCue = -1;
        session.goToCue (index);
        return;
    }

    if (index == session.getCurrentCue())
    {
        armedCue = -1;
        return;
    }

    armedCue = index;
    armedAt = juce::Time::getMillisecondCounter();
}

void StageView::beginTunerHold()    { if (! engine.isTunerOpen()) tunerPressStart = juce::jmax (1u, juce::Time::getMillisecondCounter()); }
void StageView::endTunerHold()      { tunerPressStart = 0; }
bool StageView::isTunerHoldPending() const noexcept { return tunerPressStart != 0; }
void StageView::endUnlockPress()    { unlockPressStart = 0; }

juce::String StageView::unlockProgressText() const
{
    if (unlockPressStart == 0)
        return "hold to unlock";

    const auto held = juce::Time::getMillisecondCounter() - unlockPressStart;
    return "unlocking " + juce::String (juce::jmin (100, (int) (held * 100 / unlockHoldMs))) + " %";
}

void StageView::setEditingLayout (bool shouldEdit)
{
    if (shouldEdit && locked)
        return;

    editing = shouldEdit;
    widgets.clear();   // they move between the stage and the artboard

    if (editing)
    {
        editingLayoutId = session.getLayoutForCue (session.getCurrentCue()).id;
        editor = std::make_unique<Editor> (getGap());
        editor->onPreview = [this] (const std::vector<StageWidget>& preview)
        {
            for (int i = 0; i < widgets.size() && i < (int) preview.size(); ++i)
            {
                widgets[i]->spec = preview[(size_t) i];
                widgets[i]->setBounds (cellBounds (preview[(size_t) i]));
            }
        };
        editor->onCommit = [this] (const std::vector<StageWidget>& w)
        {
            // From a menu callback or mouse-up: rebuild after it returns.
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StageView> (this), w]
            {
                if (safe != nullptr)
                    safe->commitWidgets (w);
            });
        };
        editor->onAddAt = [this] (juce::Point<int> cell) { addWidgetCell = cell; showAddWidgetMenu(); };
        editor->onSelectionChanged = [this] { selectionChanged(); };
        editor->onMoving = [this] (int index, bool moving)
        {
            if (juce::isPositiveAndBelow (index, widgets.size()))
                widgets[index]->setAlpha (moving ? state::draggedAlpha : 1.0f);
        };
        artboard->addAndMakeVisible (*editor);
    }
    else
    {
        editor = nullptr;
        editingLayoutId = {};
    }

    modeSwitch.setSelected (editing ? 2 : 0);
    inspectorButton.setToggleState (inspectorShown, juce::dontSendNotification);

    for (auto* c : std::initializer_list<juce::Component*> { &layoutsButton, &addWidgetButton, &doneButton, &inspectorButton,
                                                             hint.get(), separator.get(), &widgetPane, &canvasPane })
        c->setVisible (editing);

    for (auto* c : std::initializer_list<juce::Component*> { &statusBar, miniMeters.get(), &tunerButton, &muteButton, layoutName.get() })
        c->setVisible (! editing);

    if (! editing)
        inspectorPane.setVisible (false);

    current = shownLayout();
    resized();
    rebuildWidgets();
}

//==============================================================================
void StageView::showLayoutMenu()
{
    juce::PopupMenu menu;
    juce::Component::SafePointer<StageView> safe (this);
    const auto& stage = session.getStage();
    const auto editingId = current.id;
    const auto cueIndex = session.getCurrentCue();
    const auto cues = session.getCues();
    const auto cueLayout = juce::isPositiveAndBelow (cueIndex, (int) cues.size()) ? cues[(size_t) cueIndex]->layoutId : juce::String();

    menu.addSectionHeader ("Edit layout");

    if (stage.layouts.empty())
        menu.addItem ("Default", true, true, {});

    for (auto& layout : stage.layouts)
    {
        auto name = layout.name;

        if (layout.id == stage.defaultLayoutId || (stage.defaultLayoutId.isEmpty() && &layout == &stage.layouts.front()))
            name << "  (default)";

        menu.addItem (name, true, layout.id == editingId, [safe, id = layout.id]
        {
            if (safe != nullptr) { safe->editingLayoutId = id; safe->current = safe->shownLayout(); safe->rebuildWidgets(); safe->resized(); }
        });
    }

    auto askName = [safe] (const juce::String& title, const juce::String& start, std::function<void (juce::String)> done)
    {
        if (safe == nullptr)
            return;

        auto* window = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, safe.getComponent());
        window->addTextEditor ("name", start);
        window->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true, juce::ModalCallbackFunction::create ([window, done] (int result)
        {
            if (result == 1 && window->getTextEditorContents ("name").trim().isNotEmpty())
                done (window->getTextEditorContents ("name").trim());
        }), true);
    };

    menu.addSeparator();
    menu.addItem (juce::String (juce::CharPointer_UTF8 ("New layout (copy of this one)\xe2\x80\xa6")), [safe, askName, editingId]
    {
        askName ("New layout", "Big monitor", [safe, editingId] (juce::String name)
        {
            if (safe == nullptr) return;
            safe->editingLayoutId = safe->session.addLayout (name, editingId);
            safe->current = safe->shownLayout();
            safe->rebuildWidgets();
        });
    });
    menu.addItem (juce::String (juce::CharPointer_UTF8 ("Rename\xe2\x80\xa6")), [safe, askName, editingId, name = current.name]
    {
        askName ("Rename layout", name, [safe, editingId] (juce::String newName)
        {
            if (safe != nullptr) safe->session.renameLayout (editingId, newName);
        });
    });
    menu.addItem ("Use as the show's default", [safe, editingId] { if (safe != nullptr) safe->session.setDefaultLayout (editingId); });

    if (juce::isPositiveAndBelow (cueIndex, (int) cues.size()))
    {
        const auto cueName = cueTitle (*cues[(size_t) cueIndex]);
        menu.addItem ("Use for cue " + cueName + " only", true, cueLayout == editingId,
                      [safe, cueIndex, editingId] { if (safe != nullptr) safe->session.setCueLayout (cueIndex, editingId); });

        if (cueLayout.isNotEmpty())
            menu.addItem ("Cue " + cueName + ": back to the default layout",
                          [safe, cueIndex] { if (safe != nullptr) safe->session.setCueLayout (cueIndex, {}); });
    }

    menu.addSeparator();
    menu.addItem ("Delete this layout", stage.layouts.size() > 1, false, [safe, editingId]
    {
        if (safe != nullptr && safe->session.deleteLayout (editingId))
        {
            safe->editingLayoutId = {};
            safe->current = safe->shownLayout();
            safe->rebuildWidgets();
        }
    });
    menu.addItem ("Reset to the built-in layout", [safe]
    {
        if (safe != nullptr)
            safe->commitWidgets (makeDefaultStageLayout().widgets);
    });

    // The button stays pressed while its menu is open.
    layoutsButton.setToggleState (true, juce::dontSendNotification);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&layoutsButton), [safe] (int)
    {
        if (safe != nullptr)
            safe->layoutsButton.setToggleState (false, juce::dontSendNotification);
    });
}

void StageView::showAddWidgetMenu()
{
    juce::PopupMenu menu;
    juce::Component::SafePointer<StageView> safe (this);
    const auto cell = addWidgetCell;
    addWidgetCell = {};

    for (auto type : allStageWidgetTypes())
    {
        menu.addItem (describe (type), [safe, type, cell]
        {
            if (safe == nullptr)
                return;

            auto list = safe->current.widgets;
            list.push_back (clampToGrid (newWidget (type, cell)));

            if (safe->editor != nullptr)
                safe->editor->select ((int) list.size() - 1);

            safe->commitWidgets (list);
        });
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addWidgetButton));
}

//==============================================================================
void StageView::paint (juce::Graphics& g)
{
    g.fillAll (paint::c (colour::window));

    // Footer (§3.4): fill, top line, device line, footswitch, help.
    const auto footer = getLocalBounds().removeFromBottom (size::stageFooter + 1).toFloat();
    g.setColour (paint::c (colour::stageFooter));
    g.fillRect (footer);
    g.setColour (paint::c (colour::paneBorder));
    paint::hline (g, footer.getX(), footer.getY(), footer.getWidth());

    paint::text (g, footerDevice, footerDeviceBox, footerAlert ? type::stageFooterAlert : type::stageFooter,
                 footerAlert ? colour::danger : colour::textMuted);
    paint::text (g, footerFootswitch, footerFootswitchBox, type::stageFooter, colour::textMuted);
    paint::text (g, footerHelp, footerHelpBox, type::stageFooter, colour::textMuted, juce::Justification::centredRight);
}

void StageView::layoutToolbar()
{
    const auto bar = toolbar.getLocalBounds();

    if (editing)
    {
        // The layout editor's toolbar (44, as Edit's): logo, mode switch | Layout: ▾, + Widget, hint ... Inspector, Done.
        const auto h = size::toolbarEdit;
        const auto buttonH = size::buttonHeight + size::buttonDrop, buttonY = (h - size::buttonHeight) / 2;
        auto left = bar.getX() + size::toolbarPadX;
        toolbar.setLogoBounds ({ left + size::logoMargin, (h - size::logoH) / 2, size::logoW, size::logoH });
        left += size::logoMargin + size::logoW + size::logoMargin + size::layoutToolbarGap;

        const auto modeH = size::toolbarButtonH + 2;
        modeSwitch.setBounds (left, (h - modeH) / 2, size::modeSegmentW * 3 + 2, modeH);
        left = modeSwitch.getRight() + size::layoutSeparatorGap;
        separator->setBounds (left, (h - size::separatorH) / 2, 1, size::separatorH);
        left = separator->getRight() + size::layoutSeparatorGap;

        layoutsButton.setButtonText ("Layout: " + current.name);
        layoutsButton.setBounds (left, buttonY, juce::jmax (size::layoutsButtonW, layoutsButton.getBestWidthForHeight (buttonH)), buttonH);
        left = layoutsButton.getRight() + size::layoutToolbarGap;
        addWidgetButton.setBounds (left, buttonY, addWidgetButton.getBestWidthForHeight (buttonH), buttonH);
        left = addWidgetButton.getRight() + size::layoutHintGap;

        auto right = bar.getRight() - size::toolbarPadX;
        doneButton.setBounds (right - size::layoutDoneW, buttonY, size::layoutDoneW, buttonH);
        right = doneButton.getX() - size::layoutToolbarGap;
        const auto inspectorW = inspectorButton.getBestWidthForHeight (buttonH);
        inspectorButton.setBounds (right - inspectorW, buttonY, inspectorW, buttonH);
        right = inspectorButton.getX() - size::layoutToolbarGap;

        hint->setBounds (left, 0, juce::jmax (0, right - left), h);
        lockButton.setVisible (false);
        return;
    }

    const auto h = size::toolbarStage;
    const auto buttonH = size::stageToolbarButtonH + size::buttonDrop;
    const auto buttonY = (h - size::stageToolbarButtonH) / 2;
    const auto gap = size::stageToolbarGap;

    auto left = bar.getX() + size::stageToolbarPadX;
    toolbar.setLogoBounds ({ left + size::logoMargin, (h - size::logoH) / 2, size::logoW, size::logoH });
    left += size::logoMargin + size::logoW + size::logoMargin + gap;

    const auto modeH = size::stageModeButtonH + 2;
    modeSwitch.setBounds (left, (h - modeH) / 2, size::stageModeSegmentW * 3 + 2, modeH);
    left = modeSwitch.getRight() + gap;

    layoutName->setBounds (left, 0, layoutName->getIdealWidth(), h);
    left = layoutName->getRight() + gap;

    auto right = bar.getRight() - size::stageToolbarPadX;
    const auto fromRight = [&right, gap] (juce::Component& c, int w, int height, int y)
    {
        right -= w;
        c.setBounds (right, y, w, height);
        right -= gap;
    };
    const auto padded = [] (juce::TextButton& b)
    {
        return juce::roundToInt (textWidth (font (type::button), b.getButtonText())) + 2 * size::stageButtonPadX + 2;
    };

    fromRight (muteButton, juce::jmax (size::stageToolbarButtonW, padded (muteButton)), buttonH, buttonY);
    fromRight (tunerButton, size::stageToolbarButtonW, buttonH, buttonY);

    const auto lockShown = locked || ! layoutHas (StageWidgetType::lockButton);
    lockButton.setVisible (lockShown);

    if (lockShown)
    {
        // Locked: wide enough for the hold progress, so it doesn't jump.
        const auto lockedW = juce::roundToInt (textWidth (font (type::button), "LOCKED: unlocking 100 %")) + 2 * size::stageButtonPadX
                             + juce::roundToInt ((float) size::iconSize + 1.0f) + size::stageTriangleGap + 2;
        fromRight (lockButton, locked ? lockedW : size::stageToolbarButtonH, buttonH, buttonY);
    }

    // A narrow window drops the mini meters, then the layout name, then the LCD.
    miniMeters->setVisible (right - size::miniMetersW >= modeSwitch.getRight() + gap);

    if (miniMeters->isVisible())
        fromRight (*miniMeters, size::miniMetersW, h, 0);

    layoutName->setVisible (layoutName->getRight() <= right);
    left = layoutName->isVisible() ? layoutName->getRight() + gap : modeSwitch.getRight() + gap;

    // The LCD centred in the space between the two groups; hidden if it doesn't fit.
    const auto space = right - left;
    statusBar.setAvailableWidth (space);
    const auto barW = statusBar.getIdealWidth(), barH = kit::StatusBar::heightFor (true);
    statusBar.setVisible (barW <= space);
    statusBar.setBounds (left + (space - barW) / 2, (h - barH) / 2, barW, barH);
}

void StageView::layoutEditor (juce::Rectangle<int> body)
{
    // + Widget | artboard | widget inspector (only while one is selected and it's switched on).
    body = body.reduced (size::outerPadding);
    widgetPane.setBounds (body.removeFromLeft (size::widgetPanelWidth));
    body.removeFromLeft (size::gap);

    const auto showInspector = inspectorShown && editor != nullptr && editor->getSelected() >= 0;
    inspectorPane.setVisible (showInspector);

    if (showInspector)
    {
        inspectorPane.setBounds (body.removeFromRight (size::layoutInspectorWidth));
        body.removeFromRight (size::gap);
        layoutInspector->setBounds (inspectorPane.getContentBounds());
    }

    canvasPane.setBounds (body);
    widgetPanel->setBounds (widgetPane.getContentBounds().reduced (size::widgetListPadX - 1, 0));

    // The artboard: the stage window's shape at the scale that fits.
    const auto content = canvasPane.getContentBounds();
    const auto margin = (float) size::artboardMargin;
    contentScale = juce::jmax (0.05f, juce::jmin (((float) content.getWidth() - 2.0f * margin) / (float) juce::jmax (1, getWidth()),
                                                  ((float) content.getHeight() - 2.0f * margin) / (float) juce::jmax (1, getHeight())));
    const auto board = juce::Rectangle<int> (juce::roundToInt ((float) getWidth() * contentScale), juce::roundToInt ((float) getHeight() * contentScale))
                           .withCentre (content.getCentre());
    artboard->setBounds (board);
    artboard->setGap (getGap());

    canvasPane.setHeader ("Stage layout" + middot() + juce::String (juce::roundToInt (contentScale * 100.0f)) + "%",
                          "Drag to move" + middot() + "drag edges to resize" + middot() + "right-click for options" + middot()
                              + "double-click empty space to add");

    if (editor != nullptr)
    {
        editor->setGap (getGap());
        editor->setBounds (artboard->getGrid());
        editor->toFront (false);
    }
}

void StageView::resized()
{
    contentScale = juce::jmax (0.1f, juce::jmin ((float) getWidth() / (float) size::referenceWidth,
                                                 (float) getHeight() / (float) size::referenceHeight));

    auto area = getLocalBounds();
    toolbar.setBounds (area.removeFromTop ((editing ? size::toolbarEdit : size::toolbarStage) + 1));
    layoutToolbar();

    for (auto* bar : { &lostBar, &noticeBar, &mutedBar })
        if (bar->isVisible())
            bar->setBounds (area.removeFromTop (stripHeight (*bar)));

    area.removeFromBottom (size::stageFooter + 1);

    if (editing)
        layoutEditor (area);

    tunerOverlay.setBounds (area);
    layoutWidgets();

    footerHelpBox = {};   // placed again
    refreshFooter (last);
    repaint();
}

} // namespace encore
