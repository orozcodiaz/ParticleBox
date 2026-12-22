#pragma once
// Common processor base for Cold Rock Software plugins: buses, presets (programs), state, host bypass with
// click-free crossfade to the latency-aligned dry signal, safety limiter, meters and wet history for scopes.
// Instruments (Parlor) pass instrument = true: no input bus, MIDI in, and the "dry" signal is silence.
#include <juce_audio_processors/juce_audio_processors.h>
#include "ColdRockDSP.h"
#include "ColdRockFeatures.h"
#include "ColdRockMidiLearn.h"
#include <map>

class ColdRockProcessor : public juce::AudioProcessor
{
public:
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using ParamList = std::vector<std::unique_ptr<juce::RangedAudioParameter>>;

    ColdRockProcessor (const juce::String& productName, const juce::String& version, ParamList params, bool instrument = false);
    ~ColdRockProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { run (b, m, false); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { run (b, m, true); }
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override = 0;
    const juce::String getName() const override { return product; }
    bool acceptsMidi() const override { return isInstrument; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }

    int getNumPrograms() override { return juce::jmax (1, (int) presets.size()); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    int findProgram (const juce::String& name) const;   // factory preset index by name (case-insensitive), -1 if none
    // After finalisePresets: map a previously published factory name to the current one so sessions
    // that stored the old programName still recall the same sound.
    void addProgramAlias (const juce::String& oldName, const juce::String& currentName);
    int legacyProgram (int oldIndex) const;             // 1.0.0 program index (unsorted list) -> current index
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- settings files (EXPORT / IMPORT keys): every parameter except the bypass, as JSON
    juce::String exportJson();
    // Validates and applies a settings file. Unknown keys are ignored, numbers are clamped to each range, missing
    // parameters go to their defaults. Returns false (and leaves the sound untouched) if the file is not usable.
    bool importJson (const juce::String& text, juce::String& report);
    static constexpr const char* jsonFormat = "Cold Rock Software settings";
    static constexpr int jsonFormatVersion = 1;

    // name shown in the preset menu when the sound did not come from a factory preset (an imported file)
    juce::String getPresetName() const { const juce::SpinLock::ScopedLockType sl (nameLock); return presetName; }
    void setPresetName (const juce::String& n) { const juce::SpinLock::ScopedLockType sl (nameLock); presetName = n; }

    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const char* id, float value);

    const juce::String product, version;
    const bool isInstrument;
    juce::AudioProcessorValueTreeState apvts;
    crs::Extras extras { *this };   // undo / redo, A/B, soft clip + CLIP flag, window size (ColdRockFeatures.h)
    crs::MidiLearn midiLearn { *this };   // CC -> knob mappings (ColdRockMidiLearn.h); on for instruments, kept in the session only
    std::atomic<float> meterIn { 0.0f }, meterOut { 0.0f }, meterWet { 0.0f }, hostBpm { 120.0f };
    static constexpr float meterReleaseSeconds = 0.22f;   // peak meters fall with this time constant, whatever the block size
    static constexpr int stateVersion = 2;                 // bump when the saved-state layout changes
    std::atomic<juce::int64> bypassSkippedSamples { 0 };   // samples where the DSP was idle (fully bypassed + silent); for tests
    bool allowIdleSkip = true;                             // tests only: false = always run the DSP, even while idle
    static constexpr int histSize = 512;
    std::atomic<float> histL[histSize] {}, histR[histSize] {};
    std::atomic<int> histPos { 0 };

    // ---- parameter helpers shared by all products
    static float firstNumber (const juce::String&);
    static std::unique_ptr<juce::AudioParameterFloat> makeFloat (const char* id, const char* name, juce::NormalisableRange<float> r, float def,
                                                                 std::function<juce::String (float, int)> toText,
                                                                 std::function<float (const juce::String&)> fromText = {});
    static std::unique_ptr<juce::AudioParameterFloat> makePercent (const char* id, const char* name, float def, float maxV = 100.0f);
    static void addCommon (ParamList&, float mixDefault, bool withWetSolo, bool withDuck);
    static void addOutputAndBypass (ParamList&);   // instruments: no Mix

protected:
    // sets every parameter from id -> value (plain units), clamped; ids not in the map go to their defaults (the
    // bypass keeps its state unless it is in the map)
    void applyValues (const std::map<juce::String, float>& values, bool withGestures);

    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };
    std::vector<Preset> presets;
    // Call at the end of the product constructor once `presets` is filled, with the 1.0.0 presets first in their
    // original order. Sorts the menu alphabetically (case-insensitive), remembers the old order so sessions that
    // stored only a program index still recall the same sound, and selects `defaultName` (the sound the parameter
    // defaults describe) as the current program.
    void finalisePresets (const juce::String& defaultName, int numLegacy);

    virtual void prepareDSP (double sampleRate) = 0;   // may call setLatencySamples()
    virtual void resetDSP() = 0;
    // Process n (<= chunkSize) samples in place. L/R hold the stereo input; dryL/dryR are latency-aligned dry.
    virtual void processChunk (float* L, float* R, const float* dryL, const float* dryR, int n) = 0;
    // Instruments: called once per block before the chunks (e.g. to merge the on-screen keyboard into the MIDI), and
    // instead of processChunk while the plugin is idle (bypassed + silent), so note-offs and the pedal are not lost.
    virtual void beginBlock (juce::MidiBuffer&, int /*numSamples*/) {}
    virtual void idleChunk (int /*n*/) {}
    const juce::MidiBuffer* blockMidi = nullptr;   // this block's MIDI; the current chunk covers [chunkStart, chunkStart + n)
    int chunkStart = 0;

    inline void pushWet (float wl, float wr) noexcept
    {
        const float a = std::abs (wl), b = std::abs (wr);
        histAccL = std::max (histAccL, a); histAccR = std::max (histAccR, b);
        wetPeak = std::max (wetPeak, std::max (a, b));
        if (++histCount >= histChunk)
        {
            const int hp = histPos.load (std::memory_order_relaxed);
            histL[hp].store (std::isfinite (histAccL) ? histAccL : 0.0f, std::memory_order_relaxed);
            histR[hp].store (std::isfinite (histAccR) ? histAccR : 0.0f, std::memory_order_relaxed);
            histPos.store ((hp + 1) % histSize, std::memory_order_release);
            histAccL = histAccR = 0.0f; histCount = 0;
        }
    }

    static constexpr int chunkSize = 512;
    double sampleRateHz = 48000.0, bpm = 120.0;
    bool firstChunk = true;

private:
    static BusesProperties makeBuses (bool instrument);
    void run (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool forceBypass);

    juce::AudioParameterBool* bypassParam = nullptr;
    std::atomic<float>* pBypass = nullptr;
    float bypassMix = 0.0f, bypassStep = 0.001f, limEnv = 0.0f, limRel = 0.001f, wetPeak = 0.0f;
    float histAccL = 0.0f, histAccR = 0.0f;
    int histCount = 0, histChunk = 320, currentProgram = 0, defaultProgram = 0;
    juce::StringArray legacyProgramNames;
    juce::StringPairArray programAliases;   // old factory name -> current name
    int programFromState (const juce::ValueTree&) const;
    juce::int64 quietSamples = 0;     // consecutive samples with silent input and silent processed output
    std::vector<float> dryRing[2];
    int dryPos = 0;
    float dryL[chunkSize] {}, dryR[chunkSize] {}, scratchR[chunkSize] {};

    juce::String presetName;
    juce::SpinLock nameLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ColdRockProcessor)
};
