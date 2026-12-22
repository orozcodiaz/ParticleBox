#pragma once
#include "../Shared/ColdRockEditor.h"
#include "ParticleBoxProcessor.h"
#include "ParticleStage.h"

class ParticleBoxEditor : public ColdRockEditor
{
public:
    explicit ParticleBoxEditor (ParticleBoxProcessor&);
    ~ParticleBoxEditor() override { releaseAttachments(); }

private:
    void layoutPlugin() override;
    void refreshPlugin() override;

    ParticleBoxProcessor& pb;
    ParticleStage stage;
    crsui::Knob source { "SOURCE", true }, position { "POSITION" }, spray { "SPRAY" }, size { "SIZE" }, density { "DENSITY" },
                 scan { "SCAN", true }, window { "WINDOW" }, reverse { "REVERSE" },
                 root { "ROOT" }, detune { "DETUNE", true }, jitter { "JITTER" }, sub { "SUB" },
                 filter { "FILTER", true }, cutoff { "CUTOFF" }, resonance { "RESO" }, filterEnv { "FILTER ENV", true },
                 attack { "ATTACK" }, decay { "DECAY" }, sustain { "SUSTAIN" }, release { "RELEASE" },
                 spread { "SPREAD" }, space { "SPACE" }, spaceSize { "SPACE SIZE" }, velocity { "VELOCITY" };
};
