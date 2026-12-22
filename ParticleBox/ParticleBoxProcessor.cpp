#include "ParticleBoxProcessor.h"
#include "ParticleBoxEditor.h"

using namespace juce;

#if CRS_TEST_BUILD
 #define PARTICLEBOX_VERSION_STRING CRS_VERSION_PARTICLEBOX
#else
 #define PARTICLEBOX_VERSION_STRING JucePlugin_VersionString // set only in CMakeLists.txt
#endif

namespace
{
    String lower (const String& t) { return t.trim().toLowerCase(); }
    float numberIn (const String& t) { return t.retainCharacters ("0123456789.-+").getFloatValue(); }
    const char* noteName (int n)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return names[((n % 12) + 12) % 12];
    }

    struct PV { const char* id; float v; };
    // The sound the parameter defaults describe ("Init"); every preset is this list with some values changed.
    const std::vector<PV> defaults = {
        { "source", 0 }, { "position", 20 }, { "spray", 8 }, { "size", 90 }, { "density", 35 }, { "scan", 0.4f }, { "window", 10 }, { "reverse", 0 },
        { "root", 60 }, { "detune", 0 }, { "jitter", 4 }, { "sub", 0 },
        { "filter", 0 }, { "cutoff", 85 }, { "resonance", 10 }, { "filterEnv", 0 }, { "velocity", 60 },
        { "attack", 15 }, { "decay", 600 }, { "sustain", 90 }, { "release", 400 },
        { "spread", 45 }, { "space", 20 }, { "spaceSize", 50 }, { "output", 0 } };

    float defaultOf (const char* id) { for (auto& d : defaults) if (String (d.id) == id) return d.v; jassertfalse; return 0.0f; }

    // source 0 GLASS HARP 1 BOWED WIRE 2 FELT PIANO 3 WOOD MARIMBA 4 BRASS BELL 5 BREATH FLUTE 6 RAIN & STATIC
    //        7 PLUCKED NYLON 8 CHOIR VOWEL 9 METALLIC SCRAPE 10 WARM ORGAN 11 PERCUSSIVE CLICK (12 = user file)
    // filter 0 LP 1 BP 2 HP | scan -2..+2 (0 = freeze) | size in ms | density in grains/s | times in ms
    struct PresetDef { const char* name; std::vector<PV> changes; };
    const std::vector<PresetDef> presetDefs = {
        { "Init", {} },
        // dry, tiny grains, instant attack: pointillist droplet keys
        { "Droplet Keys",        { { "source", 11 }, { "size", 14 }, { "density", 70 }, { "scan", 0 }, { "position", 10 }, { "spray", 3 }, { "window", 70 },
                                   { "attack", 1 }, { "decay", 260 }, { "sustain", 0 }, { "release", 160 }, { "space", 0 }, { "spread", 60 }, { "jitter", 2 } } },
        // deep bass: sub oscillator plus dark, slow grains an octave down
        { "Deep Granular Bass",  { { "source", 1 }, { "size", 140 }, { "density", 40 }, { "scan", 0.2f }, { "position", 30 }, { "sub", 75 }, { "root", 60 },
                                   { "cutoff", 42 }, { "resonance", 25 }, { "filterEnv", 25 }, { "attack", 4 }, { "decay", 400 }, { "sustain", 85 }, { "release", 180 },
                                   { "spread", 10 }, { "space", 0 }, { "jitter", 0 } } },
        // glassy crystalline pluck: short bright glass grains, fast decay
        { "Crystal Pluck",       { { "source", 0 }, { "size", 38 }, { "density", 60 }, { "scan", 0.8f }, { "position", 5 }, { "spray", 4 }, { "window", 40 },
                                   { "attack", 1 }, { "decay", 900 }, { "sustain", 15 }, { "release", 700 }, { "jitter", 12 }, { "spread", 70 }, { "space", 30 }, { "spaceSize", 60 } } },
        // slow evolving shimmer pad
        { "Shimmer Pad",         { { "source", 0 }, { "size", 260 }, { "density", 28 }, { "scan", 0.15f }, { "position", 40 }, { "spray", 30 }, { "jitter", 35 },
                                   { "attack", 1800 }, { "decay", 2000 }, { "sustain", 90 }, { "release", 3500 }, { "spread", 90 }, { "space", 55 }, { "spaceSize", 80 },
                                   { "cutoff", 78 } } },
        // frozen drone: scan stopped, long grains, heavy space
        { "Frozen Drone",        { { "source", 1 }, { "size", 380 }, { "density", 14 }, { "scan", 0 }, { "position", 55 }, { "spray", 6 }, { "jitter", 18 },
                                   { "attack", 3500 }, { "release", 6000 }, { "spread", 80 }, { "space", 65 }, { "spaceSize", 95 }, { "sub", 25 }, { "cutoff", 70 } } },
        // rhythmic reverse stutter
        { "Reverse Stutter",     { { "source", 7 }, { "size", 22 }, { "density", 48 }, { "scan", 0 }, { "position", 25 }, { "spray", 2 }, { "window", 100 }, { "reverse", 100 },
                                   { "attack", 1 }, { "decay", 300 }, { "sustain", 70 }, { "release", 90 }, { "spread", 40 }, { "space", 12 } } },
        { "Glitch Hopper",       { { "source", 11 }, { "size", 30 }, { "density", 24 }, { "scan", -1.5f }, { "position", 80 }, { "spray", 45 }, { "window", 90 }, { "reverse", 50 },
                                   { "attack", 1 }, { "decay", 200 }, { "sustain", 80 }, { "release", 120 }, { "filter", 1 }, { "cutoff", 60 }, { "resonance", 35 }, { "space", 10 } } },
        // warm woody mallets
        { "Warm Wood Mallets",   { { "source", 3 }, { "size", 60 }, { "density", 45 }, { "scan", 1.0f }, { "position", 0 }, { "spray", 2 }, { "window", 30 },
                                   { "attack", 1 }, { "decay", 700 }, { "sustain", 0 }, { "release", 350 }, { "cutoff", 72 }, { "spread", 35 }, { "space", 18 }, { "jitter", 0 } } },
        // haunting vocal cloud
        { "Haunted Choir Cloud", { { "source", 8 }, { "size", 300 }, { "density", 20 }, { "scan", 0.1f }, { "position", 35 }, { "spray", 25 }, { "jitter", 22 }, { "reverse", 30 },
                                   { "attack", 2200 }, { "release", 4500 }, { "spread", 85 }, { "space", 60 }, { "spaceSize", 90 }, { "filter", 1 }, { "cutoff", 55 }, { "resonance", 20 } } },
        // breathy flute cloud
        { "Breath Flute Cloud",  { { "source", 5 }, { "size", 180 }, { "density", 22 }, { "scan", 0.3f }, { "position", 20 }, { "spray", 15 },
                                   { "attack", 600 }, { "release", 1800 }, { "filter", 2 }, { "cutoff", 22 }, { "spread", 70 }, { "space", 45 }, { "spaceSize", 70 } } },
        // metallic bell chimes
        { "Bell Chimes",         { { "source", 4 }, { "size", 120 }, { "density", 30 }, { "scan", 0.6f }, { "position", 2 }, { "spray", 5 }, { "jitter", 8 },
                                   { "attack", 1 }, { "decay", 2500 }, { "sustain", 30 }, { "release", 3000 }, { "spread", 75 }, { "space", 40 }, { "spaceSize", 75 } } },
        // experimental ambient wash from rain and static
        { "Rain Wash",           { { "source", 6 }, { "size", 340 }, { "density", 18 }, { "scan", 0.25f }, { "position", 50 }, { "spray", 60 }, { "jitter", 60 },
                                   { "attack", 2500 }, { "release", 5000 }, { "spread", 100 }, { "space", 70 }, { "spaceSize", 95 }, { "cutoff", 80 } } },
        // felt piano, soft and intimate
        { "Felt Piano Dust",     { { "source", 2 }, { "size", 75 }, { "density", 40 }, { "scan", 0.9f }, { "position", 0 }, { "spray", 3 },
                                   { "attack", 2 }, { "decay", 1400 }, { "sustain", 25 }, { "release", 900 }, { "cutoff", 66 }, { "spread", 30 }, { "space", 25 }, { "sub", 15 } } },
        // metallic scrape textures, band-passed and resonant
        { "Scraped Metal",       { { "source", 9 }, { "size", 200 }, { "density", 16 }, { "scan", -0.4f }, { "position", 45 }, { "spray", 35 }, { "window", 60 }, { "reverse", 40 },
                                   { "attack", 900 }, { "release", 2200 }, { "filter", 1 }, { "cutoff", 50 }, { "resonance", 55 }, { "spread", 80 }, { "space", 35 } } },
        // warm organ, sustained
        { "Dusty Organ",         { { "source", 10 }, { "size", 220 }, { "density", 26 }, { "scan", 0.05f }, { "position", 50 }, { "spray", 10 }, { "jitter", 6 },
                                   { "attack", 120 }, { "release", 500 }, { "cutoff", 68 }, { "spread", 40 }, { "space", 30 }, { "spaceSize", 55 } } },
        // rubbery resonant granular bass
        { "Rubber Pluck Bass",   { { "source", 7 }, { "size", 45 }, { "density", 55 }, { "scan", 1.2f }, { "position", 0 }, { "spray", 2 }, { "window", 50 },
                                   { "sub", 45 }, { "filter", 0 }, { "cutoff", 38 }, { "resonance", 60 }, { "filterEnv", 55 }, { "attack", 1 }, { "decay", 350 }, { "sustain", 20 },
                                   { "release", 200 }, { "spread", 15 }, { "space", 5 } } },
        // sparse, high, twinkling particles
        { "Twinkle Particles",   { { "source", 0 }, { "size", 18 }, { "density", 9 }, { "scan", 0.5f }, { "position", 30 }, { "spray", 50 }, { "window", 20 }, { "jitter", 45 },
                                   { "root", 48 }, { "attack", 300 }, { "release", 2500 }, { "spread", 100 }, { "space", 60 }, { "spaceSize", 85 } } },
    };
}

const StringArray& ParticleBoxProcessor::sourceChoiceNames()
{
    static const StringArray n = [] { StringArray a = pb::sourceNames(); a.add ("USER FILE"); return a; }();
    return n;
}
const StringArray& ParticleBoxProcessor::filterNames() { static const StringArray n { "LOW PASS", "BAND PASS", "HIGH PASS" }; return n; }

ColdRockProcessor::ParamList ParticleBoxProcessor::createParams()
{
    ParamList p;
    auto pct = [&] (const char* id, const char* name) { p.push_back (makePercent (id, name, defaultOf (id))); };
    auto choice = [&] (const char* id, const char* name, const StringArray& names)
    {
        const int top = names.size() - 1;
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, names, (int) defaultOf (id),
            AudioParameterChoiceAttributes().withValueFromStringFunction ([names, top] (const String& t)
            {
                const auto s = lower (t);
                for (int i = 0; i <= top; ++i) if (s.isNotEmpty() && names[i].toLowerCase() == s) return i;
                for (int i = 0; i <= top; ++i)
                {
                    const auto n = names[i].toLowerCase();
                    if (s.isNotEmpty() && (n.startsWith (s) || s.startsWith (n))) return i;
                }
                return jlimit (0, top, s.getIntValue());
            })));
    };
    auto ms = [] (float v, int) { return v >= 1000.0f ? String (v * 0.001f, v >= 10000.0f ? 1 : 2) + " s" : (v < 10.0f ? String (v, 1) : String (roundToInt (v))) + " ms"; };
    auto msIn = [] (const String& t) { const auto s = lower (t); const float v = numberIn (s); return (s.contains ("s") && ! s.contains ("ms")) ? v * 1000.0f : v; };
    auto times = [&] (const char* id, const char* name, float lo, float hi)
    { p.push_back (makeFloat (id, name, NormalisableRange<float> (lo, hi, 0.01f, 0.3f), defaultOf (id), ms, msIn)); };

    choice ("source", "Source", sourceChoiceNames());
    pct ("position", "Position");
    pct ("spray", "Spray");
    p.push_back (makeFloat ("size", "Grain Size", NormalisableRange<float> (8.0f, 400.0f, 0.1f, 0.4f), defaultOf ("size"), ms, msIn));
    p.push_back (makeFloat ("density", "Density", NormalisableRange<float> (1.0f, 150.0f, 0.1f, 0.45f), defaultOf ("density"),
        [] (float v, int) { return String (v, v < 10.0f ? 1 : 0) + " /s"; }));
    p.push_back (makeFloat ("scan", "Scan", NormalisableRange<float> (-2.0f, 2.0f, 0.01f), defaultOf ("scan"),
        [] (float v, int) { return std::abs (v) < 0.005f ? String ("FREEZE") : (v > 0 ? "+" : "") + String (v, 2) + "x"; },
        [] (const String& t) { const auto s = lower (t); if (s.startsWith ("fr")) return 0.0f; return numberIn (s); }));
    pct ("window", "Window");
    pct ("reverse", "Reverse");
    p.push_back (makeFloat ("root", "Root Note", NormalisableRange<float> (24.0f, 96.0f, 1.0f), defaultOf ("root"),
        [] (float v, int) { const int n = roundToInt (v); return String (noteName (n)) + String (n / 12 - 1); },
        [] (const String& t)
        {
            // Accept the displayed note name ("C#1", "Bb2", "C-1") as well as a plain MIDI number, so the text
            // converts back to the same note it was made from.
            const auto s = t.trim();
            static const char letters[] = "CCDDEFFGGAAB";
            static const int semis[]    = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
            const auto up = s.toUpperCase();
            int idx = -1;
            if (up.isNotEmpty())
                for (int i = 0; i < 12; ++i)
                    if (up[0] == letters[i] && (i == 0 || i == 2 || i == 4 || i == 5 || i == 7 || i == 9 || i == 11)) { idx = i; break; }
            if (idx >= 0)
            {
                int semi = semis[idx], pos = 1;
                while (pos < up.length() && (up[pos] == '#' || up[pos] == 'B'))
                {
                    // 'B' right after a letter is a flat only if an octave follows or it ends the accidental run;
                    // the note letter B itself is handled above, so any later 'B' is a flat.
                    semi += up[pos] == '#' ? 1 : -1;
                    ++pos;
                }
                const auto octText = up.substring (pos).trim();
                if (octText.isNotEmpty() && (octText.containsOnly ("0123456789-") ))
                {
                    const int octave = octText.getIntValue();
                    return (float) jlimit (24, 96, (octave + 1) * 12 + semi);
                }
                if (octText.isEmpty())
                    return (float) jlimit (24, 96, 60 + semi); // note name without octave: assume octave 4
            }
            return (float) jlimit (24, 96, roundToInt (numberIn (s)));
        } ));
    p.push_back (makeFloat ("detune", "Detune", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), defaultOf ("detune"),
        [] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " ct"; }));
    pct ("jitter", "Pitch Jitter");
    pct ("sub", "Sub");
    choice ("filter", "Filter Type", filterNames());
    pct ("cutoff", "Cutoff");
    pct ("resonance", "Resonance");
    p.push_back (makeFloat ("filterEnv", "Filter Env", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), defaultOf ("filterEnv"),
        [] (float v, int) { return (v > 0.05f ? "+" : "") + String (roundToInt (v)) + " %"; }));
    pct ("velocity", "Velocity");
    times ("attack", "Attack", 0.5f, 10000.0f);
    times ("decay", "Decay", 5.0f, 15000.0f);
    pct ("sustain", "Sustain");
    times ("release", "Release", 5.0f, 20000.0f);
    pct ("spread", "Stereo Spread");
    pct ("space", "Space");
    pct ("spaceSize", "Space Size");
    addOutputAndBypass (p);
    return p;
}

ParticleBoxProcessor::ParticleBoxProcessor() : ColdRockProcessor ("ParticleBox", PARTICLEBOX_VERSION_STRING, createParams(), true)
{
    for (int i = 0; i < pb::kNumSources; ++i) bank[(size_t) i] = pb::generateSource (i);
    formats.registerBasicFormats();
    engine.vis = &vis;
    midiLearn.reserve (64);
    for (auto& pd : presetDefs)
    {
        Preset pr { pd.name, {} };
        for (auto& d : defaults)
        {
            float v = d.v;
            for (auto& c : pd.changes) if (String (c.id) == d.id) v = c.v;
            pr.values.push_back ({ d.id, v });
        }
        presets.push_back (std::move (pr));
    }
    finalisePresets ("Init", 0);
}

ParticleBoxProcessor::~ParticleBoxProcessor() = default;

//============================================================================== sources
const pb::Sample* ParticleBoxProcessor::activeSource() const noexcept
{
    const int src = jlimit (0, pb::kUserSource, (int) (param ("source") + 0.5f));
    if (src == pb::kUserSource)
        if (auto* u = userCurrent.load (std::memory_order_acquire)) return &u->sample;
    if (src == pb::kUserSource) return &bank[(size_t) jlimit (0, pb::kNumSources - 1, fallbackSource)];
    return &bank[(size_t) src];
}

int ParticleBoxProcessor::activeSourceIndex() const noexcept
{
    const int src = jlimit (0, pb::kUserSource, (int) (param ("source") + 0.5f));
    if (src == pb::kUserSource && userCurrent.load() == nullptr) return jlimit (0, pb::kNumSources - 1, fallbackSource);
    return src;
}

String ParticleBoxProcessor::userSampleName() const
{
    if (auto* u = userCurrent.load()) return u->name;
    return savedUserPath.isNotEmpty() ? File (savedUserPath).getFileName() : String();
}

String ParticleBoxProcessor::userSamplePath() const
{
    if (auto* u = userCurrent.load()) return u->path;
    return savedUserPath;
}

void ParticleBoxProcessor::installUser (std::unique_ptr<UserData> u)
{
    UserData* raw = u.get();
    userOwned.push_back (std::move (u));
    userCurrent.store (raw, std::memory_order_release);
    savedUserPath = raw->path;
    missingUser.store (false);
    serial.fetch_add (1);
}

bool ParticleBoxProcessor::loadUserSample (const File& file, String& error)
{
    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) { error = "Unsupported or unreadable audio file"; return false; }
    const double srcRate = reader->sampleRate > 1000.0 ? reader->sampleRate : 44100.0;
    const int64 maxLen = (int64) (srcRate * 120.0);            // up to 2 minutes
    const int len = (int) jmin (reader->lengthInSamples, maxLen);
    if (len < 64) { error = "The file is too short"; return false; }
    AudioBuffer<float> buf ((int) jmax (1u, reader->numChannels), len);
    reader->read (&buf, 0, len, 0, true, true);

    auto u = std::make_unique<UserData>();
    u->path = file.getFullPathName();
    u->name = file.getFileName();
    u->sample.rate = srcRate;
    u->sample.l.resize ((size_t) len);
    u->sample.r.resize ((size_t) len);
    const int ch = buf.getNumChannels();
    for (int i = 0; i < len; ++i)
    {
        const float l = buf.getSample (0, i);
        const float r = ch > 1 ? buf.getSample (1, i) : l;
        u->sample.l[(size_t) i] = std::isfinite (l) ? l : 0.0f;
        u->sample.r[(size_t) i] = std::isfinite (r) ? r : 0.0f;
    }
    // pad the end with silence so the last grain reads cleanly, remove DC, normalise the peak
    for (int k = 0; k < 8; ++k) { u->sample.l.push_back (0.0f); u->sample.r.push_back (0.0f); }
    for (auto* c : { &u->sample.l, &u->sample.r })
    {
        double m = 0; for (float v : *c) m += v; m /= (double) c->size();
        for (auto& v : *c) v -= (float) m;
    }
    float pk = 0.0f;
    for (int i = 0; i < len; ++i) pk = std::max (pk, std::max (std::abs (u->sample.l[(size_t) i]), std::abs (u->sample.r[(size_t) i])));
    if (pk < 1.0e-5f) { error = "The file is silent"; return false; }
    const float g = 0.89f / pk;
    for (auto& v : u->sample.l) v *= g;
    for (auto& v : u->sample.r) v *= g;

    const int cur = jlimit (0, pb::kUserSource, (int) (param ("source") + 0.5f));
    if (cur != pb::kUserSource) fallbackSource = cur;
    installUser (std::move (u));
    setParam ("source", (float) pb::kUserSource);
    collectRetired();
    return true;
}

void ParticleBoxProcessor::clearUserSample()
{
    userCurrent.store (nullptr, std::memory_order_release);
    savedUserPath.clear();
    missingUser.store (false);
    if ((int) (param ("source") + 0.5f) == pb::kUserSource) setParam ("source", (float) fallbackSource);
    serial.fetch_add (1);
    collectRetired();
}

void ParticleBoxProcessor::collectRetired()
{
    const juce::uint32 now = audioClock.load (std::memory_order_acquire);
    UserData* cur = userCurrent.load();
    for (auto it = userOwned.begin(); it != userOwned.end();)
    {
        UserData* d = it->get();
        const juce::uint32 seen = d->lastSeen.load (std::memory_order_acquire);
        // keep anything the audio thread touched in the last few blocks; unseen ones were never played
        if (d != cur && seen != 0 && now - seen < 8) { ++it; continue; }
        if (d == cur) { ++it; continue; }
        it = userOwned.erase (it);
    }
}

void ParticleBoxProcessor::getStateInformation (MemoryBlock& dest)
{
    apvts.state.setProperty ("userSamplePath", userSamplePath(), nullptr);
    apvts.state.setProperty ("userFallback", fallbackSource, nullptr);
    ColdRockProcessor::getStateInformation (dest);
}

void ParticleBoxProcessor::setStateInformation (const void* data, int size)
{
    ColdRockProcessor::setStateInformation (data, size);
    fallbackSource = jlimit (0, pb::kNumSources - 1, (int) apvts.state.getProperty ("userFallback", 0));
    const String path = apvts.state.getProperty ("userSamplePath", String()).toString();
    if (path.isEmpty())
    {
        if (userCurrent.load() != nullptr) clearUserSample();
        savedUserPath.clear();
        return;
    }
    if (path == userSamplePath() && userCurrent.load() != nullptr) return;
    String err;
    if (! loadUserSample (File (path), err))
    {
        // missing or unreadable: remember the path, play the fallback built-in source
        userCurrent.store (nullptr, std::memory_order_release);
        savedUserPath = path;
        missingUser.store (true);
        serial.fetch_add (1);
    }
}

//============================================================================== DSP
void ParticleBoxProcessor::prepareDSP (double sr)
{
    setLatencySamples (0);
    engine.prepare (sr);
    spaceFx.prepare (sr);
    dcR = 1.0f - (float) (2.0 * juce::MathConstants<double>::pi * 8.0 / sr);
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0f;
    sOut.reset (sr, 0.03);
    sSpace.reset (sr, 0.05);
}

void ParticleBoxProcessor::resetDSP()
{
    engine.reset();
    spaceFx.reset();
    bendNorm = 0.0f;
    for (int i = 0; i < 128; ++i) { physDown[i] = false; keyHeld[i].store (false); }
    sOut.setCurrentAndTargetValue (Decibels::decibelsToGain (param ("output")));
    sSpace.setCurrentAndTargetValue (param ("space") * 0.01f);
    spaceFx.setTargets (sSpace.getCurrentValue(), param ("spaceSize") * 0.01f, 0.0f, 0.22f, 380.0f, 0.35f, true);
    publishSource();
}

void ParticleBoxProcessor::publishSource()
{
    const pb::Sample* s = activeSource();
    if (auto* u = userCurrent.load (std::memory_order_acquire))
        if (s == &u->sample) u->lastSeen.store (audioClock.load (std::memory_order_relaxed) + 1, std::memory_order_release);
    engine.setSource (s);
}

void ParticleBoxProcessor::beginBlock (MidiBuffer& midi, int numSamples)
{
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);
    audioClock.fetch_add (1, std::memory_order_acq_rel);
}

void ParticleBoxProcessor::handleMidi (const MidiMessage& m, bool idle)
{
    if (m.isNoteOn())
    {
        const int n = jlimit (0, 127, m.getNoteNumber());
        physDown[n] = true;
        if (! idle) engine.noteOn (n, m.getFloatVelocity());
    }
    else if (m.isNoteOff()) { const int n = jlimit (0, 127, m.getNoteNumber()); physDown[n] = false; engine.noteOff (n); }
    else if (m.isSustainPedalOn()) engine.setSustain (true);
    else if (m.isSustainPedalOff()) engine.setSustain (false);
    else if (m.isAllSoundOff()) { engine.allSoundOff(); for (auto& d : physDown) d = false; }
    else if (m.isAllNotesOff()) { engine.allNotesOff(); for (auto& d : physDown) d = false; }
    else if (m.isResetAllControllers()) { engine.setSustain (false); bendNorm = 0.0f; }
    else if (m.isPitchWheel()) bendNorm = jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8192.0f);
    engine.setBend (bendNorm * (float) bendRange);
}

void ParticleBoxProcessor::idleChunk (int n)
{
    if (blockMidi != nullptr)
        for (auto it = blockMidi->findNextSamplePosition (chunkStart); it != blockMidi->cend(); ++it)
        {
            const auto meta = *it;
            if (meta.samplePosition >= chunkStart + n) break;
            handleMidi (meta.getMessage(), true);
        }
    vis.count.store (0);
    publishUI();
}

void ParticleBoxProcessor::updateSettings()
{
    auto& s = engine.set;
    auto pc = [this] (const char* id) { return param (id) * 0.01f; };
    s.position = pc ("position"); s.spray = pc ("spray"); s.sizeMs = param ("size"); s.density = param ("density");
    s.scan = param ("scan"); s.window = pc ("window"); s.reverse = pc ("reverse");
    s.root = param ("root"); s.detune = param ("detune"); s.jitter = pc ("jitter"); s.sub = pc ("sub");
    s.filterType = jlimit (0, 2, (int) (param ("filter") + 0.5f)); s.cutoff = pc ("cutoff"); s.resonance = pc ("resonance");
    s.filterEnv = param ("filterEnv") * 0.01f; s.velocity = pc ("velocity");
    s.attack = param ("attack") * 0.001f; s.decay = param ("decay") * 0.001f; s.sustain = pc ("sustain"); s.release = param ("release") * 0.001f;
    s.spread = pc ("spread");
    bendRange = 2;
    engine.setBend (bendNorm * (float) bendRange);
    sSpace.setTargetValue (pc ("space"));
    spaceFx.setTargets (sSpace.getCurrentValue(), pc ("spaceSize"), 0.0f, 0.22f * pc ("space"), 380.0f, 0.35f, false);
    sOut.setTargetValue (Decibels::decibelsToGain (param ("output")));
    publishSource();
}

void ParticleBoxProcessor::processChunk (float* L, float* R, const float*, const float*, int n)
{
    updateSettings();
    int pos = 0;
    auto renderEngine = [&] (int from, int to)
    {
        if (to > from) engine.render (L + from, R + from, to - from);
    };
    if (blockMidi != nullptr)
    {
        for (auto it = blockMidi->findNextSamplePosition (chunkStart); it != blockMidi->cend(); ++it)
        {
            const auto meta = *it;
            const int t = meta.samplePosition - chunkStart;
            if (t >= n) break;
            if (t > pos) { renderEngine (pos, t); pos = t; }
            handleMidi (meta.getMessage(), false);
        }
    }
    renderEngine (pos, n);

    for (int i = 0; i < n; ++i)
    {
        float xl = std::isfinite (L[i]) ? L[i] : 0.0f, xr = std::isfinite (R[i]) ? R[i] : 0.0f;
        sSpace.getNextValue();
        spaceFx.process (xl, xr);
        const float og = sOut.getNextValue();
        xl *= og; xr *= og;
        // gentle soft ceiling below the shared safety limiter
        // DC blocker (~8 Hz) so reversed / asymmetric grain clouds never carry an offset
        const float yl = xl - dcX[0] + dcR * dcY[0], yr = xr - dcX[1] + dcR * dcY[1];
        dcX[0] = xl; dcY[0] = pb::flushD (yl); dcX[1] = xr; dcY[1] = pb::flushD (yr);
        xl = yl; xr = yr;
        xl = std::tanh (xl * 0.9f) / 0.9f * 0.98f; xr = std::tanh (xr * 0.9f) / 0.9f * 0.98f;
        if (! std::isfinite (xl)) xl = 0.0f;
        if (! std::isfinite (xr)) xr = 0.0f;
        L[i] = xl; R[i] = xr;
        pushWet (xl, xr);
    }
    publishUI();
}

void ParticleBoxProcessor::publishUI()
{
    for (int i = 0; i < 128; ++i)
        keyHeld[i].store (physDown[i] || keyboardState.isNoteOn (1, i), std::memory_order_relaxed);
    for (int v = 0; v < pb::kMaxVoices; ++v) voiceLevelUI[v].store (engine.voiceLevel (v), std::memory_order_relaxed);
    activeVoicesUI.store (engine.activeVoices());
}

AudioProcessorEditor* ParticleBoxProcessor::createEditor() { return new ParticleBoxEditor (*this); }

#if ! CRS_TEST_BUILD
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ParticleBoxProcessor(); }
#endif
