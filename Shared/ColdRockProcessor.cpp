#include "ColdRockProcessor.h"

using namespace juce;

AudioProcessor::BusesProperties ColdRockProcessor::makeBuses (bool instrument)
{
    if (instrument) return BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true);
    return BusesProperties()
             .withInput  ("Input",  AudioChannelSet::stereo(), true)
             .withOutput ("Output", AudioChannelSet::stereo(), true);
}

ColdRockProcessor::ColdRockProcessor (const String& productName, const String& ver, ParamList params, bool instrument)
    : AudioProcessor (makeBuses (instrument)),
      product (productName), version (ver), isInstrument (instrument),
      apvts (*this, nullptr, "COLDROCK", Layout (params.begin(), params.end()))
{
    pBypass = apvts.getRawParameterValue ("bypass");
    bypassParam = dynamic_cast<AudioParameterBool*> (apvts.getParameter ("bypass"));
    midiLearn.enabled = instrument;   // effects take no MIDI
    extras.getProgram = [this] { return currentProgram; };
    extras.getName = [this] { return getPresetName(); };
    extras.setProgramAndName = [this] (int prg, const String& nm)
    {
        if (isPositiveAndBelow (prg, (int) presets.size())) currentProgram = prg;
        setPresetName (nm);
        updateHostDisplay();
    };
}

float ColdRockProcessor::firstNumber (const String& t)
{
    return t.trimCharactersAtStart ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ :").getFloatValue();
}

std::unique_ptr<AudioParameterFloat> ColdRockProcessor::makeFloat (const char* id, const char* name, NormalisableRange<float> r, float def,
                                                                   std::function<String (float, int)> toText,
                                                                   std::function<float (const String&)> fromText)
{
    if (! fromText) fromText = [] (const String& t) { return firstNumber (t); };
    return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
        AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toText)).withValueFromStringFunction (std::move (fromText)));
}

std::unique_ptr<AudioParameterFloat> ColdRockProcessor::makePercent (const char* id, const char* name, float def, float maxV)
{
    return makeFloat (id, name, NormalisableRange<float> (0.0f, maxV, 0.1f), def, [] (float v, int) { return String (roundToInt (v)) + "%"; });
}

void ColdRockProcessor::addCommon (ParamList& p, float mixDefault, bool withWetSolo, bool withDuck)
{
    p.push_back (makePercent ("mix", "Mix", mixDefault));
    if (withDuck) p.push_back (makePercent ("duck", "Ducking", 0.0f));
    p.push_back (makeFloat ("output", "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                            [] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; }));
    auto onOff = AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? String ("ON") : String ("OFF"); });
    if (withWetSolo) p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "wetSolo", 1 }, "Wet Solo", false, onOff));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false,
        AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? String ("OFF (bypassed)") : String ("ON"); })
                                     .withValueFromStringFunction ([] (const String& t) { const auto s = t.trim().toLowerCase();
                                                                                          return s.startsWith ("off") || s.contains ("bypass") || s == "1" || s == "true"; })));
}

void ColdRockProcessor::addOutputAndBypass (ParamList& p)
{
    p.push_back (makeFloat ("output", "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                            [] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; }));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false,
        AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? String ("OFF (bypassed)") : String ("ON"); })
                                     .withValueFromStringFunction ([] (const String& t) { const auto s = t.trim().toLowerCase();
                                                                                          return s.startsWith ("off") || s.contains ("bypass") || s == "1" || s == "true"; })));
}

bool ColdRockProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    if (isInstrument) return in.isDisabled();
    if (in != AudioChannelSet::stereo() && in != AudioChannelSet::mono()) return false;
    return in.size() <= out.size();
}

void ColdRockProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRateHz = sampleRate;
    prepareDSP (sampleRate);
    const int lat = getLatencySamples();
    for (auto& r : dryRing) r.assign ((size_t) jmax (1, lat), 0.0f);
    dryPos = 0;
    limRel = 1.0f - std::exp (-1.0f / (0.08f * (float) sampleRate));
    bypassStep = 1.0f / (0.025f * (float) sampleRate);
    bypassMix = pBypass->load() > 0.5f ? 1.0f : 0.0f;
    histChunk = jmax (1, (int) (sampleRate / 150.0));
    limEnv = 0.0f;
    quietSamples = 0;
    firstChunk = true;
    resetDSP();
}

void ColdRockProcessor::run (AudioBuffer<float>& buffer, MidiBuffer& midi, bool forceBypass)
{
    ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    for (int c = numIn; c < numOut; ++c) buffer.clear (c, 0, n);
    if (numOut == 0 || n == 0) return;
    blockMidi = &midi;
    midiLearn.process (midi);   // learned CCs move their parameters (host MIDI only, before the on-screen keys are merged)
    beginBlock (midi, n);

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                if (*b > 1.0) bpm = jlimit (20.0, 999.0, *b);
    hostBpm.store ((float) bpm);

    const int lat = getLatencySamples();
    const int ringSize = (int) dryRing[0].size();
    const float bypassTarget = (forceBypass || pBypass->load() > 0.5f) ? 1.0f : 0.0f;
    constexpr float limThresh = 0.966f;  // -0.3 dBFS
    float* o0 = buffer.getWritePointer (0);
    float* o1 = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    float peakIn = 0.0f, peakOut = 0.0f;
    const bool softClipOn = extras.softClip.load (std::memory_order_relaxed);   // SOFT CLIP key (default off)
    bool overs = false;
    wetPeak = 0.0f;

    for (int start = 0; start < n; start += chunkSize)
    {
        const int len = jmin (chunkSize, n - start);
        chunkStart = start;
        float* L = o0 + start;
        float* R = o1 != nullptr ? o1 + start : scratchR;
        if (numIn < 2) std::copy (L, L + len, R);

        for (int i = 0; i < len; ++i)
        {
            peakIn = std::max (peakIn, std::max (std::abs (L[i]), std::abs (R[i])));
            if (lat > 0 && lat == ringSize)
            {
                dryL[i] = dryRing[0][(size_t) dryPos]; dryRing[0][(size_t) dryPos] = L[i];
                dryR[i] = dryRing[1][(size_t) dryPos]; dryRing[1][(size_t) dryPos] = R[i];
                dryPos = (dryPos + 1) % ringSize;
            }
            else { dryL[i] = L[i]; dryR[i] = R[i]; }
        }

        // CPU saver: once the bypass fade is complete and both the input and the effect's tail have been silent for longer
        // than the tail (+ latency), the effect output is inaudible and discarded anyway, so the DSP is skipped. Its state is
        // silent, so it resumes seamlessly the moment audio arrives or the plugin is switched back on (the crossfade still runs).
        constexpr float silence = 1.0e-5f;   // -100 dBFS
        float inPk = 0.0f;
        for (int i = 0; i < len; ++i) inPk = std::max (inPk, std::max (std::abs (L[i]), std::abs (R[i])));
        const double tailSec = jlimit (0.0, 60.0, getTailLengthSeconds());
        const auto quietNeeded = (int64) ((tailSec + 0.05) * sampleRateHz) + lat + chunkSize;
        const bool idle = allowIdleSkip && bypassTarget >= 1.0f && bypassMix >= 1.0f && ! firstChunk && inPk < silence && quietSamples >= quietNeeded;

        if (idle)
        {
            for (int i = 0; i < len; ++i) { L[i] = dryL[i]; R[i] = dryR[i]; pushWet (0.0f, 0.0f); }
            idleChunk (len);
            bypassSkippedSamples.fetch_add (len, std::memory_order_relaxed);
        }
        else
        {
            processChunk (L, R, dryL, dryR, len);
            firstChunk = false;
            float outPk = 0.0f;
            for (int i = 0; i < len; ++i) outPk = std::max (outPk, std::max (std::abs (L[i]), std::abs (R[i])));
            quietSamples = (inPk < silence && outPk < silence) ? quietSamples + len : 0;
        }

        for (int i = 0; i < len; ++i)
        {
            float l = L[i], r = R[i];
            if (softClipOn) { l = crs::softClip (l); r = crs::softClip (r); }
            if (std::abs (l) > 1.0f || std::abs (r) > 1.0f) overs = true;   // CLIP lamp: over 0 dBFS before the safety limiter
            const float pk = std::max (std::abs (l), std::abs (r));
            limEnv = pk > limEnv ? pk : limEnv + limRel * (pk - limEnv);
            if (limEnv > limThresh) { const float g = limThresh / limEnv; l *= g; r *= g; }

            if (bypassMix < bypassTarget) bypassMix = std::min (bypassTarget, bypassMix + bypassStep);
            else if (bypassMix > bypassTarget) bypassMix = std::max (bypassTarget, bypassMix - bypassStep);
            if (bypassMix >= 1.0f) { l = dryL[i]; r = dryR[i]; }
            else if (bypassMix > 0.0f)
            {
                const float w = bypassMix * bypassMix * (3.0f - 2.0f * bypassMix);   // S-curve: no kink where the fade starts or ends
                l += w * (dryL[i] - l); r += w * (dryR[i] - r);
            }

            peakOut = std::max (peakOut, std::max (std::abs (l), std::abs (r)));
            if (o1 != nullptr) { L[i] = l; R[i] = r; }
            else L[i] = 0.5f * (l + r);
        }
    }

    blockMidi = nullptr;
    if (overs && bypassTarget < 1.0f) extras.clipped.store (true, std::memory_order_relaxed);

    if (! std::isfinite (o0[n - 1]) || (o1 != nullptr && ! std::isfinite (o1[n - 1])) || ! std::isfinite (limEnv))
    {
        resetDSP();
        buffer.clear();
        limEnv = 0.0f; peakOut = 0.0f; wetPeak = 0.0f;
    }

    // time-based release: the same fall speed (dB per second) for any buffer size or sample rate
    const float release = std::exp (-(float) n / (meterReleaseSeconds * (float) sampleRateHz));
    meterIn.store (std::max (peakIn, meterIn.load() * release));
    meterOut.store (std::max (peakOut, meterOut.load() * release));
    meterWet.store (std::max (wetPeak, meterWet.load() * release));
}

void ColdRockProcessor::setParam (const char* id, float v)
{
    // wrapped in a gesture so hosts (Live) record UI clicks and preset recalls as clean automation
    if (auto* prm = apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
        prm->endChangeGesture();
    }
}

void ColdRockProcessor::setCurrentProgram (int index)
{
    if (! isPositiveAndBelow (index, (int) presets.size())) return;
    extras.aboutToChange();   // the whole recall (and the menu name) is one undo step
    currentProgram = index;
    setPresetName ({});
    for (auto& [id, v] : presets[(size_t) index].values) setParam (id.toRawUTF8(), v);
}

int ColdRockProcessor::findProgram (const String& name) const
{
    String n = name.trim();
    for (int i = 0; i < programAliases.size(); ++i)
        if (programAliases.getAllKeys()[i].equalsIgnoreCase (n))
        {
            n = programAliases.getAllValues()[i];
            break;
        }
    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].name.equalsIgnoreCase (n)) return (int) i;
    return -1;
}

void ColdRockProcessor::addProgramAlias (const String& oldName, const String& currentName)
{
    const auto oldN = oldName.trim(), newN = currentName.trim();
    if (oldN.isNotEmpty() && newN.isNotEmpty() && ! oldN.equalsIgnoreCase (newN))
        programAliases.set (oldN, newN);
}

int ColdRockProcessor::legacyProgram (int oldIndex) const
{
    if (isPositiveAndBelow (oldIndex, legacyProgramNames.size()))
        if (const int i = findProgram (legacyProgramNames[oldIndex]); i >= 0) return i;
    return defaultProgram;
}

void ColdRockProcessor::finalisePresets (const String& defaultName, int numLegacy)
{
    legacyProgramNames.clear();
    for (int i = 0; i < jmin (numLegacy, (int) presets.size()); ++i) legacyProgramNames.add (presets[(size_t) i].name);
    std::stable_sort (presets.begin(), presets.end(),
                      [] (const Preset& a, const Preset& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    jassert (std::adjacent_find (presets.begin(), presets.end(),
                                 [] (const Preset& a, const Preset& b) { return a.name.equalsIgnoreCase (b.name); }) == presets.end());
    defaultProgram = jmax (0, findProgram (defaultName));
    currentProgram = defaultProgram;
}

int ColdRockProcessor::programFromState (const ValueTree& tree) const
{
    // Sessions from 1.0.0 store the program only as an index into the old, unsorted preset list; newer ones also
    // store its name, which survives any future reordering.
    if (tree.hasProperty ("programName"))
        if (const int i = findProgram (tree["programName"].toString()); i >= 0) return i;
    if (tree.hasProperty ("programName"))   // saved by a newer build whose preset no longer exists here
        return jlimit (0, jmax (0, (int) presets.size() - 1), (int) tree.getProperty ("program", defaultProgram));
    return legacyProgram ((int) tree.getProperty ("program", 0));
}

const String ColdRockProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets.size()) ? presets[(size_t) i].name : String ("Default");
}

void ColdRockProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", stateVersion, nullptr);
    state.setProperty ("program", currentProgram, nullptr);
    extras.saveTo (state);   // window size, soft clip, A/B slots
    midiLearn.saveTo (state);   // MIDI learn mappings (only when there are some)
    state.setProperty ("programName", getProgramName (currentProgram), nullptr);
    state.setProperty ("presetName", getPresetName(), nullptr);   // non-empty after an IMPORT
    // fixed attribute order: a state loaded from the host keeps its own order otherwise, and the same settings must
    // save to the same bytes (CLAP hosts and clap-validator compare them)
    {
        juce::NamedValueSet props;
        for (int k = 0; k < state.getNumProperties(); ++k) props.set (state.getPropertyName (k), state.getProperty (state.getPropertyName (k)));
        std::vector<juce::Identifier> ids;
        for (auto& nv : props) ids.push_back (nv.name);
        std::sort (ids.begin(), ids.end(), [] (const juce::Identifier& x, const juce::Identifier& y) { return x.toString() < y.toString(); });
        state.removeAllProperties (nullptr);
        for (auto& id : ids) state.setProperty (id, props[id], nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void ColdRockProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            extras.loadFrom (tree);   // also removes the CRS_EXTRAS child before the parameters are read
            midiLearn.loadFrom (tree);   // same for CRS_MIDI; sessions without it have no mappings
            // stateVersion 1 was the first Parlor layout (with the cabinet "finish" of the old piano drawing),
            // 2 drops the finish. Later versions add their migrations here.
            const int savedVersion = (int) tree.getProperty ("stateVersion", 0);
            if (savedVersion < 1) { /* legacy state: parameter IDs and ranges are identical, nothing to convert */ }
            tree.removeProperty ("finish", nullptr);   // older sessions: the finish no longer exists, ignore it
            tree.removeProperty ("stateVersion", nullptr);
            const auto importedName = tree.getProperty ("presetName", String()).toString();   // set by an IMPORT, else empty
            tree.removeProperty ("presetName", nullptr);
            currentProgram = programFromState (tree);
            apvts.replaceState (tree);
            setPresetName (importedName);
        }
}

void ColdRockProcessor::applyValues (const std::map<String, float>& values, bool withGestures)
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
        {
            const auto it = values.find (rp->getParameterID());
            if (it == values.end() && rp == getBypassParameter()) continue;   // imports never switch the plugin on or off
            const auto& range = rp->getNormalisableRange();
            const float plain = it != values.end() && std::isfinite (it->second)
                                  ? jlimit (range.start, range.end, it->second)
                                  : rp->convertFrom0to1 (rp->getDefaultValue());
            const float norm = jlimit (0.0f, 1.0f, rp->convertTo0to1 (plain));
            if (withGestures) rp->beginChangeGesture();
            rp->setValueNotifyingHost (norm);
            if (withGestures) rp->endChangeGesture();
        }
}

//==============================================================================
String ColdRockProcessor::exportJson()
{
    auto* root = new DynamicObject();
    root->setProperty ("format", jsonFormat);
    root->setProperty ("formatVersion", jsonFormatVersion);
    root->setProperty ("plugin", product);
    root->setProperty ("pluginVersion", version);
    const auto nm = getPresetName();
    root->setProperty ("name", nm.isNotEmpty() ? nm : getProgramName (currentProgram));
    auto* prm = new DynamicObject();
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
        {
            if (rp->getParameterID() == "bypass") continue;   // the POWER key is not part of a sound
            const float v = rp->convertFrom0to1 (rp->getValue());
            if (auto* ch = dynamic_cast<AudioParameterChoice*> (rp)) prm->setProperty (rp->getParameterID(), ch->getCurrentChoiceName());
            else if (dynamic_cast<AudioParameterBool*> (rp) != nullptr) prm->setProperty (rp->getParameterID(), v > 0.5f);
            else prm->setProperty (rp->getParameterID(), std::round ((double) v * 10000.0) / 10000.0);
        }
    root->setProperty ("parameters", var (prm));
    return JSON::toString (var (root), false, 4);
}

bool ColdRockProcessor::importJson (const String& text, String& report)
{
    var json;
    const auto res = JSON::parse (text, json);
    if (res.failed() || ! json.isObject()) { report = "Not a valid JSON settings file"; return false; }
    if (json.hasProperty ("plugin") && json["plugin"].toString().trim().compareIgnoreCase (product) != 0
        && json["plugin"].toString().trim().compareIgnoreCase (crs::legacyProductName (product)) != 0)
    {
        report = "This file is for " + json["plugin"].toString().substring (0, 40) + ", not " + product;
        return false;
    }
    if (json.hasProperty ("formatVersion") && (int) json["formatVersion"] > jsonFormatVersion)
        report = "newer file format, read what is known; ";
    // tolerant: settings under "parameters", or (hand-written files) directly at the top level
    const var src = json["parameters"].isObject() ? json["parameters"] : json;
    auto* obj = src.getDynamicObject();
    if (obj == nullptr) { report = "No settings in this file"; return false; }

    std::map<String, float> values;
    int used = 0, clamped = 0, ignored = 0;
    static const StringArray meta { "format", "formatVersion", "plugin", "pluginVersion", "name" };
    for (auto& kv : obj->getProperties())
    {
        const String id = kv.name.toString();
        auto* rp = dynamic_cast<RangedAudioParameter*> (apvts.getParameter (id));
        if (id == "bypass" || meta.contains (id)) continue;   // the POWER key and file metadata are not settings
        if (rp == nullptr) { ++ignored; continue; }
        const auto& v = kv.value;
        float plain = std::numeric_limits<float>::quiet_NaN();
        if (v.isBool()) plain = (bool) v ? 1.0f : 0.0f;
        else if (v.isInt() || v.isInt64() || v.isDouble()) plain = (float) (double) v;
        else if (v.isString())
        {
            const auto t = v.toString().trim();
            if (auto* ch = dynamic_cast<AudioParameterChoice*> (rp))
            {
                const int idx = ch->choices.indexOf (t, true);
                plain = idx >= 0 ? (float) idx : (t.containsOnly ("0123456789") && t.isNotEmpty() ? (float) t.getIntValue() : plain);
            }
            else if (t.equalsIgnoreCase ("true") || t.equalsIgnoreCase ("on")) plain = 1.0f;
            else if (t.equalsIgnoreCase ("false") || t.equalsIgnoreCase ("off")) plain = 0.0f;
            else if (t.isNotEmpty()) plain = rp->convertFrom0to1 (rp->getValueForText (t));
        }
        if (! std::isfinite (plain)) { ++ignored; continue; }
        const auto& range = rp->getNormalisableRange();
        if (plain < range.start || plain > range.end) ++clamped;
        values[id] = jlimit (range.start, range.end, plain);
        ++used;
    }
    if (used == 0) { report = "No " + product + " settings found in this file"; return false; }

    applyValues (values, true);
    auto name = json["name"].toString().trim().substring (0, 60);
    setPresetName (name.isNotEmpty() ? name : String ("Imported"));
    report << used << " settings loaded";
    if (clamped > 0) report << ", " << clamped << " clamped to range";
    if (ignored > 0) report << ", " << ignored << " unknown ignored";
    return true;
}
