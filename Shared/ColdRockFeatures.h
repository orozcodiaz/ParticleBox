#pragma once
// Cold Rock Software common features (identical in every plugin's Shared/ folder):
//  - undo / redo of everything changed from the faceplate (knob moves, presets, imports, A/B switches)
//  - A/B compare slots
//  - output soft clip (optional, default off) and the CLIP flag for the faceplate lamp
//  - window size (75 / 100 / 125 / 150 %)
// All of it is kept in the plugin state (a "CRIO_EXTRAS" child), so a session reopens the way it was left.
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>

namespace crs
{

// Product renamed in December 2026 (the Crio* names). Codes, bundle IDs and the state format are unchanged; this
// lets settings files and user presets saved under the old name keep working.
inline juce::String legacyProductName (const juce::String& product)
{
    static const char* const names[][2] = {
        { "Vestry", "Crioverb" },
        { "Courier", "Criolay" },
        { "Choirmaker", "Criochorus" },
        { "Glintworks", "Criograin" },
        { "Firecracker", "Criodrive" },
        { "Hearth", "Criotube" },
        { "Spool", "Criotape" },
        { "Varnish", "Criotone" },
        { "Pressus", "Criocomp" },
        { "Sluice", "Criogate" },
        { "Parlor", "Crioreed" },
        { "Porchlight", "Criodream" },
        { "Gaslamp", "Criohaze" },
        { "Slowburn", "Criovoid" },
        { "Forgeworks", "Criophat" },
        { "Amberline", "Criowave" },
        { "Coppersmith", "Criowest" },
        { "WhirlMachine", "Criochaos" },
        { "Incandor", "Criophone" },
        { "Escapistum", "Crioarp" },
    };
    for (auto& n : names)
        if (product.equalsIgnoreCase (n[0])) return n[1];
    return {};
}
// Gentle output soft clip: untouched below -3 dBFS, then a smooth tanh knee that approaches 0 dBFS.
inline float softClip (float x) noexcept
{
    constexpr float t = 0.70794578f;   // -3 dBFS
    const float a = std::abs (x);
    if (a <= t) return x;
    return std::copysign (t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t)), x);
}

// Every parameter except POWER (plain values), plus which preset name the menu shows.
struct Snapshot
{
    std::map<juce::String, float> values;
    int program = 0;
    juce::String name;
    bool valid = false;
};

class Extras : private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    explicit Extras (juce::AudioProcessor&);
    ~Extras() override;

    // set by the processor: read / restore the preset menu selection (factory program index + custom name)
    std::function<int()> getProgram;
    std::function<juce::String()> getName;
    std::function<void (int, const juce::String&)> setProgramAndName;

    // ---- output stage (read by the audio thread)
    std::atomic<bool> softClip { false };   // SOFT CLIP key; off = the sound is exactly as before
    std::atomic<bool> clipped { false };    // set by the audio thread when the output hit 0 dBFS before the limiter
    std::atomic<float> uiScale { 1.0f };    // editor size: 0.75, 1, 1.25, 1.5
    static float snapScale (float s);

    // ---- undo / redo (message thread)
    bool canUndo() const { return undo.canUndo(); }
    bool canRedo() const { return undo.canRedo(); }
    void doUndo();
    void doRedo();
    void clearHistory() { pending = false; undo.clearUndoHistory(); }
    void aboutToChange();   // call before a multi-parameter change made from the faceplate (preset recall): one undo step

    // ---- A/B compare
    int activeSlot() const { return active; }
    void selectSlot (int slot);       // stores the current sound in the active slot, then recalls the other one
    void copyToOtherSlot();           // A -> B (or B -> A when B is active)

    // ---- state
    void saveTo (juce::ValueTree& state) const;
    void loadFrom (juce::ValueTree& state);   // reads and removes the CRS_EXTRAS child; clears the undo history

    Snapshot capture() const;
    void apply (const Snapshot&);             // with host gestures, not recorded
    void applyUndoable (const Snapshot&);     // recorded as one undo step

    // ---- user presets: ~/Library/Audio/Presets/Cold Rock Software/<Plugin>/*.json
    static juce::File userPresetFolder (const juce::String& product);
    static juce::Array<juce::File> userPresets (const juce::String& product);

private:
    struct Change;
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override;
    void handleAsyncUpdate() override;
    void commit (const Snapshot& before);
    static juce::ValueTree slotToTree (const Snapshot&, int index);
    static Snapshot slotFromTree (const juce::ValueTree&);

    juce::AudioProcessor& proc;
    std::vector<juce::RangedAudioParameter*> params;   // all but the bypass
    juce::UndoManager undo { 30000, 60 };
    Snapshot before;
    bool pending = false, applying = false;
    std::atomic<bool> suppress { false };
    Snapshot slots[2];
    int active = 0;
};
} // namespace crs
