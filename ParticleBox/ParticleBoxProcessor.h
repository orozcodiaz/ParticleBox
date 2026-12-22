#pragma once
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Shared/ColdRockProcessor.h"
#include "GrainEngine.h"
#include "SpaceDSP.h"

class ParticleBoxProcessor : public ColdRockProcessor
{
public:
    ParticleBoxProcessor();
    ~ParticleBoxProcessor() override;

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 10.0; }
    static ParamList createParams();
    static const juce::StringArray& sourceChoiceNames();
    static const juce::StringArray& filterNames();

    juce::MidiKeyboardState keyboardState;

    std::atomic<bool> keyHeld[128] {};
    std::atomic<float> voiceLevelUI[pb::kMaxVoices] {};
    std::atomic<int> activeVoicesUI { 0 };
    pb::GrainVis vis;

    // ---- sources (message thread)
    // Loads a WAV / AIFF / FLAC file as the user source. Returns false (and leaves the current source) on failure.
    bool loadUserSample (const juce::File& file, juce::String& error);
    void clearUserSample();
    bool hasUserSample() const noexcept { return userCurrent.load() != nullptr; }
    juce::String userSampleName() const;
    juce::String userSamplePath() const;
    bool userSampleMissing() const noexcept { return missingUser.load(); }
    // the source the engine plays right now (built-in, user, or the fallback when the user file is missing)
    const pb::Sample* activeSource() const noexcept;
    int activeSourceIndex() const noexcept;     // 0..11, or 12 for the user file
    const pb::Sample& builtIn (int i) const noexcept { return bank[(size_t) juce::jlimit (0, pb::kNumSources - 1, i)]; }
    juce::uint32 sourceSerial() const noexcept { return serial.load(); }
    void collectRetired();                       // frees user samples the audio thread no longer reads

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

protected:
    void prepareDSP (double sampleRate) override;
    void resetDSP() override;
    void processChunk (float* L, float* R, const float* dryL, const float* dryR, int n) override;
    void beginBlock (juce::MidiBuffer&, int numSamples) override;
    void idleChunk (int n) override;

private:
    struct UserData
    {
        pb::Sample sample;
        juce::String path, name;
        std::atomic<juce::uint32> lastSeen { 0 };
    };

    void handleMidi (const juce::MidiMessage&, bool idle);
    void updateSettings();
    void publishUI();
    void publishSource();
    void installUser (std::unique_ptr<UserData>);

    std::array<pb::Sample, pb::kNumSources> bank;
    pb::Engine engine;
    space::Space spaceFx;
    juce::SmoothedValue<float> sOut, sSpace;

    juce::AudioFormatManager formats;
    std::vector<std::unique_ptr<UserData>> userOwned;      // message thread
    std::atomic<UserData*> userCurrent { nullptr };
    std::atomic<juce::uint32> audioClock { 0 };
    std::atomic<bool> missingUser { false };
    std::atomic<juce::uint32> serial { 0 };
    juce::String savedUserPath;                             // path remembered even when the file is missing
    int fallbackSource = 0;
    bool physDown[128] {};
    float bendNorm = 0.0f;
    float dcX[2] {}, dcY[2] {}, dcR = 0.999f;
    int bendRange = 2;
};
