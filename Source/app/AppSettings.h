// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include "model/MidiMapping.h"
#include "model/Routing.h"

namespace encore
{

/** Per-machine settings: audio device, buffer size, guitar input, master volume.

    These live in %APPDATA%\Encore\Encore.settings, never inside a show, so the
    same show folder runs on any computer (see the architecture doc).
    Message thread only.
*/
class AppSettings
{
public:
    AppSettings();

    /** Settings kept in `folder` instead of the user's app-data folder (tests). */
    explicit AppSettings (const juce::File& folder);

    /** %APPDATA%\Encore: settings, logs, the crash recovery file. */
    juce::File getFolder() const;

    std::unique_ptr<juce::XmlElement> getAudioDeviceState() const;
    void setAudioDeviceState (const juce::XmlElement* state);

    /** The guitar input before routing (0-based); routing's first input
        replaces it (getRouting() migrates it once). */
    int getGuitarInputChannel() const;
    void setGuitarInputChannel (int channel);

    /** This computer's named inputs and outputs (milestone 11). The first
        time: input "Guitar" on the old guitar input, output "Main" on all. */
    RoutingConfig getRouting() const;
    void setRouting (const RoutingConfig& routing);

    /** Whether routing was ever saved on this computer (false: before milestone 11). */
    bool hasRouting() const;

    /** The bottom row: the mixer view open (vertical meters and faders) or collapsed. */
    bool getMixerViewOpen() const;
    void setMixerViewOpen (bool open);

    /** FX Units (U1): the G7's response curve shown above the pedal in the
        block stage (the header's Curve toggle). On until switched off. */
    bool getPedalEqCurveShown() const;
    void setPedalEqCurveShown (bool shown);

    /** An FX Unit's view in its block header, per computer: the G7's Curve,
        the S2's Display (U2, README §6, Proposed), the X4's Look (on =
        Display, off = Rack). On until changed. */
    bool getFxViewShown (const juce::String& typeId) const;
    void setFxViewShown (const juce::String& typeId, bool shown);

    /** The latency limit for blocks (MODULES-PLAN §3.5; U2): the most
        latency a patch's blocks may add before it shows amber (the block
        header, the status bar, the pre-show check). Settings › Audio, per
        computer, 10 ms until changed (Adrian, 9 Dec: Natural phase, Linear
        Low and the look-ahead stay normal; Linear Medium and up show amber). */
    static constexpr double defaultBlockLatencyLimitMs = 10.0;
    static constexpr double minBlockLatencyLimitMs = 0.0, maxBlockLatencyLimitMs = 50.0;
    double getBlockLatencyLimitMs() const;
    void setBlockLatencyLimitMs (double ms);

    float getMasterGainDecibels() const;
    void setMasterGainDecibels (float dB);

    /** The layout editor's widget inspector (Inspector toggle, key I). */
    bool getLayoutInspectorShown() const;
    void setLayoutInspectorShown (bool shown);

    /** The Settings window's tab used last ("audio", "midi" or "plugins"):
        Settings… opens on it (design v3.2). First time: "audio". */
    juce::String getSettingsTab() const;
    void setSettingsTab (const juce::String& tab);

    /** Last file loaded into a block type (e.g. the amp), reloaded at start-up
        until shows and patches (milestone 4) remember this properly. */
    juce::File getLastFile (const juce::String& blockTypeId) const;
    void setLastFile (const juce::String& blockTypeId, const juce::File& file);

    /** The show open when Encore last closed. */
    juce::File getLastShowFolder() const;
    void setLastShowFolder (const juce::File& folder);

    /** This computer's MIDI mappings (defaults until changed). */
    std::vector<MidiBinding> getMidiBindings() const;
    void setMidiBindings (const std::vector<MidiBinding>& bindings);

    /** The MIDI output cue messages go to (device identifier, empty = none). */
    juce::String getMidiOutput() const;
    void setMidiOutput (const juce::String& identifier);

    /** Where file choosers open. */
    juce::File getLastBrowseFolder() const;
    void setLastBrowseFolder (const juce::File& folder);

    /** Writes to disk now (also happens automatically on change). */
    void save();

private:
    juce::PropertiesFile& file() const;

    mutable juce::ApplicationProperties properties;
};

} // namespace encore
