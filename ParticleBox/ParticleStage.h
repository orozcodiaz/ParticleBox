#pragma once
// ParticleBox centre strip: an amber waveform display of the active source with live glowing grain playheads, the
// scan position marker, the source name, a LOAD key and drag-and-drop of WAV / AIFF / FLAC files, plus voice LEDs.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include "GrainEngine.h"

class ParticleBoxProcessor;

class ParticleStage : public juce::Component,
                      public juce::FileDragAndDropTarget,
                      public juce::SettableTooltipClient,
                      private juce::Timer
{
public:
    explicit ParticleStage (ParticleBoxProcessor&);
    ~ParticleStage() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

    void update();
    std::function<void (const juce::String&, bool)> onStatus;   // message for the editor status line
    void loadFile (const juce::File&);
    void setHoverForSnapshot (bool h) { hover = h; repaint(); }

    static constexpr int kBins = 720;

private:
    void timerCallback() override { update(); }
    void rebuildWaveform();
    void chooseFile();
    static bool isAudioFile (const juce::String&);

    ParticleBoxProcessor& proc;
    juce::TextButton loadBtn { "LOAD" }, clearBtn { "CLEAR" };
    juce::Rectangle<float> waveArea, infoArea;
    std::vector<float> peakHi, peakLo;
    juce::uint32 seenSerial = 0xffffffffu;
    int seenSource = -1;
    bool hover = false, dragging = false;
    float grainPos[pb::kVisGrains] {}, grainAmp[pb::kVisGrains] {};
    int grainCount = 0;
    float scanShown = 0.0f;
    float voiceShown[pb::kMaxVoices] {};
    std::unique_ptr<juce::FileChooser> chooser;
};
