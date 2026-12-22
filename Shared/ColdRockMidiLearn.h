#pragma once
// Cold Rock Software MIDI learn (generic: this file and ColdRockMidiLearn.cpp are identical in every plugin's Shared/
// folder; only plugins that take MIDI turn it on, with `enabled = true`).
//  - Right-click a knob -> MIDI Learn, then move a controller (CC) on the keyboard: the CC is bound to that knob.
//  - A CC drives its parameter through the parameter itself (setValueNotifyingHost), so the host sees the movement
//    (automation recording, the generic UI) and every smoother of the plugin applies as usual.
//  - Any MIDI channel. One CC per parameter, one parameter per CC (binding a CC that is taken moves it).
//  - Reserved controllers are never learned and never bound: bank select, data entry / RPN / NRPN, channel mode
//    messages (120-127) and whatever the plugin reserves itself (Parlor: 1 mod wheel, 64 sustain pedal).
//  - The mappings live in the plugin state (a "CRS_MIDI" child, written only when something is mapped) so a session
//    reopens with them. They are NOT part of presets, A/B slots, user presets or JSON settings files.
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>

namespace crs
{
class MidiLearn
{
public:
    explicit MidiLearn (juce::AudioProcessor&);

    bool enabled = false;                    // set by the processor before the editor opens (instruments)
    void reserve (int cc);                   // the plugin already uses this controller itself
    bool isReserved (int cc) const noexcept { return cc < 0 || cc > 127 || reserved[cc]; }

    // ---- audio thread: call once per block with the host MIDI (before the plugin consumes it)
    void process (const juce::MidiBuffer&);

    // ---- message thread
    void startLearn (const juce::String& paramID);   // the next unreserved CC is bound to this parameter
    void cancelLearn() { learnIdx.store (-1); ++revisionCounter; }
    juce::String learningID() const;                 // empty when not learning
    int ccFor (const juce::String& paramID) const;   // -1 when not mapped
    void forget (const juce::String& paramID);
    void clearAll();
    int numMapped() const noexcept { return mapped.load(); }
    int revision() const noexcept { return revisionCounter.load(); }   // changes with every mapping / learn change
    bool bind (const juce::String& paramID, int cc);                    // programmatic (tests, state)

    void saveTo (juce::ValueTree& state) const;      // adds CRS_MIDI only when something is mapped
    void loadFrom (juce::ValueTree& state);          // reads and removes CRS_MIDI; none = no mappings (older sessions)

private:
    int indexOf (const juce::String& id) const;
    void bindIndex (int paramIdx, int cc) noexcept;
    void recount() noexcept;

    juce::AudioProcessor& proc;
    std::vector<juce::RangedAudioParameter*> params;   // everything except the bypass
    std::atomic<int> ccToParam[128];
    std::atomic<int> learnIdx { -1 }, mapped { 0 }, revisionCounter { 0 };
    bool reserved[128] {};
};
} // namespace crs
