#include "ParticleBoxEditor.h"

using namespace juce;
using namespace crsui;

ParticleBoxEditor::ParticleBoxEditor (ParticleBoxProcessor& p)
    : ColdRockEditor (p, "CR-810", "Granular sample-cloud synthesizer: 12 built-in sources or your own WAV / AIFF / FLAC file, "
                      "played as clouds of windowed grains by up to 10 polyphonic voices, with a multimode filter, sub oscillator and space."),
      pb (p), stage (p)
{
    addAndMakeVisible (stage);
    stage.onStatus = [this] (const String& t, bool err) { showStatus (t, err); };
    struct K { Knob* k; const char* id; const char* tip; bool choice; };
    const K list[] = {
        { &source, "source", "Source: 12 built-in sounds, or USER FILE loaded with LOAD or dropped on the waveform", true },
        { &position, "position", "Where in the source new notes start reading grains", false },
        { &spray, "spray", "Random scatter of the grain start positions around the scan position", false },
        { &size, "size", "Length of each grain, 8 ms to 400 ms", false },
        { &density, "density", "How many grains are started per second in each voice", false },
        { &scan, "scan", "Speed at which the grain position drifts through the source: -2x to +2x, 0 = FREEZE", false },
        { &window, "window", "Grain envelope: 0% smooth Hann, 100% sharp trapezoid", false },
        { &reverse, "reverse", "Chance that a grain plays backwards", false },
        { &root, "root", "Key that plays the source at its original pitch", false },
        { &detune, "detune", "Fine tuning in cents", false },
        { &jitter, "jitter", "Random pitch offset per grain: shimmer and chorus spread", false },
        { &sub, "sub", "Clean sine sub oscillator, one octave below the played note", false },
        { &filter, "filter", "Filter type: LOW PASS, BAND PASS, HIGH PASS", true },
        { &cutoff, "cutoff", "Filter cutoff", false },
        { &resonance, "resonance", "Filter resonance", false },
        { &filterEnv, "filterEnv", "How much the amplitude envelope opens (or closes) the filter", false },
        { &velocity, "velocity", "Velocity sensitivity", false },
        { &attack, "attack", "Amplitude attack", false }, { &decay, "decay", "Amplitude decay", false },
        { &sustain, "sustain", "Amplitude sustain", false }, { &release, "release", "Amplitude release", false },
        { &spread, "spread", "Random stereo placement of the grains", false },
        { &space, "space", "Built-in stereo space (reverb and echo); 0% is fully dry", false },
        { &spaceSize, "spaceSize", "Decay time of the space", false },
    };
    for (auto& k : list)
    {
        attach (*k.k, k.id);
        k.k->slider.setTooltip (k.tip);
        if (k.choice) k.k->valueLabel.accepts = [] (const String& t) { return t.trim().isNotEmpty(); };
    }
    finishSetup();
}

void ParticleBoxEditor::refreshPlugin()
{
    stage.update();
    pb.collectRetired();
}

void ParticleBoxEditor::layoutPlugin()
{
    const Rectangle<int> stageR { 70, kTop, 1064, 200 };
    stage.setBounds (stageR);
    addPanel (stageR, "");

    constexpr int pad = 8, gap = 10, knobTop = 36;
    const int top = stageR.getBottom() + 8;
    const int bottom = kH - 16;
    const int grainH = 196;
    const Rectangle<int> grainR { stageR.getX(), top, stageR.getWidth(), grainH };
    addPanel (grainR, "GRAIN");
    {
        Knob* ks[] = { &source, &position, &spray, &size, &density, &scan, &window, &reverse };
        const int cw = (grainR.getWidth() - 2 * pad) / 8;
        for (int i = 0; i < 8; ++i) ks[i]->setBounds (grainR.getX() + pad + i * cw, grainR.getY() + knobTop, cw, grainH - knobTop - 6);
    }
    const int row2 = grainR.getBottom() + 8;
    const int row2H = bottom - row2;
    const int pw = (stageR.getWidth() - gap) / 2;
    struct Pnl { const char* title; std::vector<Knob*> ks; };
    const Pnl cols[2] = { { "TONE", { &root, &detune, &jitter, &sub, &filter, &cutoff, &resonance, &filterEnv } },
                          { "AMP & SPACE", { &attack, &decay, &sustain, &release, &velocity, &spread, &space, &spaceSize } } };
    for (int c = 0; c < 2; ++c)
    {
        const Rectangle<int> r { stageR.getX() + c * (pw + gap), row2, pw, row2H };
        addPanel (r, cols[c].title);
        const int cw = (r.getWidth() - 2 * pad) / 4;
        const int rh = (r.getHeight() - knobTop - 4) / 2;
        for (int i = 0; i < 8; ++i)
            cols[c].ks[(size_t) i]->setBounds (r.getX() + pad + (i % 4) * cw, r.getY() + knobTop + (i / 4) * rh, cw, rh - 2);
    }
}
