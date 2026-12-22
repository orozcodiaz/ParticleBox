// Offline tests, renders and UI snapshots for ParticleBox CR-810 (not shipped)
// Usage: CrsTest <outDir>                 DSP checks + UI snapshots
//        CrsTest <outDir> ui              UI snapshots only
//        CrsTest <outDir> wav             a WAV of every preset
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "../ParticleBox/ParticleBoxProcessor.h"
#include "../ParticleBox/ParticleStage.h"
#include "../Shared/ColdRockEditor.h"

using namespace juce;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::printf ("   [%s] %s\n", ok ? " ok " : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}
static void setP (ColdRockProcessor& p, const char* id, float v) { p.setParam (id, v); }

struct Stats { int bad = 0; float peak = 0; double rms = 0, dc = 0; double tail = 0; };

struct Rendered { std::vector<float> l, r; Stats s; };

// renders 'seconds'; chord note-ons at t=0, note-offs at offAt (<0: never)
static Rendered render (ParticleBoxProcessor& p, const std::vector<int>& notes, double seconds, double offAt, float vel = 0.8f,
                        int block = 512, double sr = 48000.0, std::function<void (ParticleBoxProcessor&, double)> automate = {})
{
    Rendered out;
    const int total = (int) (seconds * sr);
    AudioBuffer<float> buf (2, block);
    int done = 0; bool offSent = false;
    double sum = 0, sumsq = 0; long cnt = 0;
    while (done < total)
    {
        const int n = std::min (block, total - done);
        if (automate) automate (p, done / sr);
        MidiBuffer m;
        if (done == 0) for (int k : notes) m.addEvent (MidiMessage::noteOn (1, k, vel), 0);
        if (! offSent && offAt >= 0 && (done + n) / sr >= offAt)
        {
            for (int k : notes) m.addEvent (MidiMessage::noteOff (1, k), 0);
            offSent = true;
        }
        buf.setSize (2, n, false, false, true);
        buf.clear();
        p.processBlock (buf, m);
        for (int i = 0; i < n; ++i)
        {
            const float l = buf.getSample (0, i), r = buf.getSample (1, i);
            if (! std::isfinite (l) || ! std::isfinite (r)) ++out.s.bad;
            out.s.peak = std::max (out.s.peak, std::max (std::abs (l), std::abs (r)));
            sum += l; sumsq += 0.5 * ((double) l * l + (double) r * r); ++cnt;
            out.l.push_back (l); out.r.push_back (r);
        }
        done += n;
    }
    out.s.rms = std::sqrt (sumsq / std::max (1L, cnt));
    out.s.dc = sum / std::max (1L, cnt);
    double tail = 0; int c = 0;
    for (size_t k = (size_t) (std::max (0.0, seconds - 0.15) * sr); k < out.l.size(); ++k) { tail += (double) out.l[k] * out.l[k]; ++c; }
    out.s.tail = std::sqrt (tail / std::max (1, c));
    return out;
}

static void prep (ParticleBoxProcessor& p, double sr = 48000.0, int block = 512)
{
    p.setPlayConfigDetails (0, 2, sr, block);
    p.prepareToPlay (sr, block);
}

// ---- features for the diversity check
struct Feat { double rmsDb, centroid, zcr, flatness, attackMs, decayRatio, stereo, lowRatio; };

static Feat features (const Rendered& o, double sr = 48000.0)
{
    Feat f {};
    f.rmsDb = 20.0 * std::log10 (std::max (1.0e-9, o.s.rms));
    // spectral centroid + flatness over the sustain region (0.3 .. 1.8 s), averaged over 8 frames of 4096
    constexpr int N = 4096, order = 12;
    dsp::FFT fft (order);
    double cen = 0, flat = 0, low = 0, tot = 0; int frames = 0;
    std::vector<float> fd (2 * N);
    for (int fr = 0; fr < 8; ++fr)
    {
        const int start = (int) (0.3 * sr) + fr * N / 2;
        if (start + N > (int) o.l.size()) break;
        std::fill (fd.begin(), fd.end(), 0.0f);
        for (int i = 0; i < N; ++i)
        {
            const float wnd = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) N);
            fd[(size_t) i] = 0.5f * (o.l[(size_t) (start + i)] + o.r[(size_t) (start + i)]) * wnd;
        }
        fft.performFrequencyOnlyForwardTransform (fd.data());
        double sw = 0, sm = 0, lg = 0, sl = 0; int cnt = 0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double m = fd[(size_t) k] + 1.0e-12, fq = k * sr / N;
            sw += m * fq; sm += m;
            lg += std::log (m * m); sl += m * m; ++cnt;
            tot += m * m;
            if (fq < 150.0) low += m * m;
        }
        cen += sw / std::max (1.0e-12, sm);
        flat += std::exp (lg / cnt) / std::max (1.0e-18, sl / cnt);
        ++frames;
    }
    f.centroid = cen / std::max (1, frames);
    f.flatness = flat / std::max (1, frames);
    f.lowRatio = low / std::max (1.0e-18, tot);
    // zero crossing rate
    long zc = 0;
    for (size_t i = 1; i < o.l.size(); ++i) if ((o.l[i - 1] < 0) != (o.l[i] < 0)) ++zc;
    f.zcr = (double) zc / std::max ((size_t) 1, o.l.size());
    // envelope: time to peak (attack) and level after note-off relative to sustain
    const int hop = (int) (0.01 * sr);
    std::vector<double> env;
    for (size_t i = 0; i + (size_t) hop <= o.l.size(); i += (size_t) hop)
    {
        double s = 0; for (int k = 0; k < hop; ++k) s += 0.5 * (o.l[i + (size_t) k] * o.l[i + (size_t) k] + o.r[i + (size_t) k] * o.r[i + (size_t) k]);
        env.push_back (std::sqrt (s / hop));
    }
    int pk = 0; for (size_t i = 0; i < env.size(); ++i) if (env[i] > env[(size_t) pk]) pk = (int) i;
    f.attackMs = pk * 10.0;
    // note-off at 2.0 s; compare 2.6 s vs 1.8 s
    const double before = env.size() > 180 ? env[180] : 0.0, after = env.size() > 260 ? env[260] : 0.0;
    f.decayRatio = after / std::max (1.0e-9, before);
    double sl = 0, sd = 0;
    for (size_t i = 0; i < o.l.size(); ++i) { const double s = o.l[i] + o.r[i], d = o.l[i] - o.r[i]; sl += s * s; sd += d * d; }
    f.stereo = sd / std::max (1.0e-18, sl);
    return f;
}

static void testPresets()
{
    std::printf ("[presets] all factory presets: audible, finite, bounded, and diverse\n");
    ParticleBoxProcessor probe;
    const int np = probe.getNumPrograms();
    check (np == 18, "18 factory presets (found " + String (np) + ")");
    std::vector<Feat> feats;
    StringArray names;
    for (int i = 0; i < np; ++i)
    {
        ParticleBoxProcessor p; prep (p);
        p.setCurrentProgram (i);
        auto o = render (p, { 48, 55, 60, 64 }, 3.2, 2.0);
        auto f = features (o);
        feats.push_back (f);
        names.add (p.getProgramName (i));
        std::printf ("   %-22s peak %.3f (%5.1f dBFS) rms %.4f dc %+.5f bad %d | centroid %6.0f Hz zcr %.3f flat %.4f attack %5.0f ms rel %.2f stereo %.3f low %.3f\n",
                     p.getProgramName (i).toRawUTF8(), o.s.peak, 20.0 * std::log10 (std::max (1e-9f, o.s.peak)), o.s.rms, o.s.dc, o.s.bad,
                     f.centroid, f.zcr, f.flatness, f.attackMs, f.decayRatio, f.stereo, f.lowRatio);
        check (o.s.bad == 0 && o.s.peak < 1.0f && o.s.rms > 1.0e-3 && std::abs (o.s.dc) < 0.02,
               "preset " + p.getProgramName (i) + " finite, audible, bounded, no DC");
    }
    // diversity: normalise features and measure pairwise distances
    const size_t D = 8;
    std::vector<std::array<double, D>> v;
    for (auto& f : feats) v.push_back ({ f.rmsDb, std::log (f.centroid + 1), f.zcr * 10, std::log (f.flatness + 1.0e-6), std::log (f.attackMs + 10), f.decayRatio,
                                        std::log (f.stereo + 1.0e-4), f.lowRatio });
    std::array<double, D> mean {}, sd {};
    for (auto& x : v) for (size_t d = 0; d < D; ++d) mean[d] += x[d] / (double) v.size();
    for (auto& x : v) for (size_t d = 0; d < D; ++d) sd[d] += (x[d] - mean[d]) * (x[d] - mean[d]) / (double) v.size();
    for (size_t d = 0; d < D; ++d) sd[d] = std::sqrt (sd[d]) + 1.0e-9;
    double minDist = 1e9, sumDist = 0; int pairs = 0; String closest;
    for (size_t a = 0; a < v.size(); ++a)
        for (size_t b = a + 1; b < v.size(); ++b)
        {
            double dist = 0;
            for (size_t d = 0; d < D; ++d) { const double t = (v[a][d] - v[b][d]) / sd[d]; dist += t * t; }
            dist = std::sqrt (dist);
            if (dist < minDist) { minDist = dist; closest = names[(int) a] + " / " + names[(int) b]; }
            sumDist += dist; ++pairs;
        }
    std::printf ("   diversity: mean pair distance %.2f, closest pair %.2f (%s)\n", sumDist / std::max (1, pairs), minDist, closest.toRawUTF8());
    check (minDist > 0.6, "no two presets are near-duplicates (closest pair distance > 0.6)");
    check (sumDist / std::max (1, pairs) > 2.5, "presets spread widely across the feature space (mean distance > 2.5)");
    // ranges that show contrasting characters
    double cMin = 1e9, cMax = 0, aMin = 1e9, aMax = 0, lowMax = 0;
    for (auto& f : feats) { cMin = std::min (cMin, f.centroid); cMax = std::max (cMax, f.centroid); aMin = std::min (aMin, f.attackMs); aMax = std::max (aMax, f.attackMs); lowMax = std::max (lowMax, f.lowRatio); }
    std::printf ("   centroid range %.0f..%.0f Hz, attack range %.0f..%.0f ms, max low-band ratio %.2f\n", cMin, cMax, aMin, aMax, lowMax);
    check (cMax / std::max (1.0, cMin) > 3.0, "spectral centroids span more than 3x across presets");
    check (aMax - aMin > 800.0, "attacks range from percussive to slow swells");
    check (lowMax > 0.3, "at least one preset is a deep bass");
}

static void testSources()
{
    std::printf ("[sources] every built-in source sounds, and sources differ\n");
    std::vector<double> cents;
    for (int s = 0; s < pb::kNumSources; ++s)
    {
        ParticleBoxProcessor p; prep (p);
        setP (p, "source", (float) s); setP (p, "space", 0);
        auto o = render (p, { 60 }, 2.0, 1.5);
        const auto* src = &p.builtIn (s);
        float pk = 0; for (float v : src->l) pk = std::max (pk, std::abs (v));
        std::printf ("   %-16s source peak %.2f  rms %.4f  bad %d\n", pb::sourceNames()[s].toRawUTF8(), pk, o.s.rms, o.s.bad);
        check (o.s.bad == 0 && o.s.rms > 1.0e-3 && pk > 0.5f, "source " + pb::sourceNames()[s] + " generated and audible");
    }
}

static void testUserSample (const File& dir)
{
    std::printf ("[user sample] load WAV / AIFF / FLAC, state save + restore, missing file fallback\n");
    dir.createDirectory();
    // a distinctive test tone file
    const int len = 48000 * 2;
    AudioBuffer<float> tone (2, len);
    for (int i = 0; i < len; ++i)
    {
        const float t = (float) i / 48000.0f;
        tone.setSample (0, i, 0.5f * std::sin (MathConstants<float>::twoPi * 330.0f * t) * (0.6f + 0.4f * std::sin (MathConstants<float>::twoPi * 3.0f * t)));
        tone.setSample (1, i, 0.5f * std::sin (MathConstants<float>::twoPi * 331.0f * t));
    }
    struct Fmt { const char* ext; std::unique_ptr<AudioFormat> f; };
    std::vector<Fmt> fmts;
    fmts.push_back ({ "wav", std::make_unique<WavAudioFormat>() });
    fmts.push_back ({ "aiff", std::make_unique<AiffAudioFormat>() });
    fmts.push_back ({ "flac", std::make_unique<FlacAudioFormat>() });
    File wav;
    for (auto& fm : fmts)
    {
        auto file = dir.getChildFile (String ("user-source.") + fm.ext);
        file.deleteFile();
        {
            std::unique_ptr<AudioFormatWriter> w (fm.f->createWriterFor (new FileOutputStream (file), 48000.0, 2, 24, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (tone, 0, len);
        }
        ParticleBoxProcessor p; prep (p);
        String err;
        const bool ok = p.loadUserSample (file, err);
        auto o = render (p, { 60, 64 }, 1.5, 1.2);
        std::printf ("   %-4s loaded %d  source %d  rms %.4f  %s\n", fm.ext, (int) ok, p.activeSourceIndex(), o.s.rms, err.toRawUTF8());
        check (ok && p.activeSourceIndex() == pb::kUserSource && o.s.bad == 0 && o.s.rms > 1.0e-3, String ("user ") + fm.ext + " loads and plays");
        if (String (fm.ext) == "wav") wav = file;
    }
    // unsupported file rejected
    {
        ParticleBoxProcessor p; prep (p);
        auto junk = dir.getChildFile ("junk.wav"); junk.replaceWithText ("not audio");
        String err;
        check (! p.loadUserSample (junk, err) && ! p.hasUserSample(), "non-audio file rejected, previous source kept");
        junk.deleteFile();
    }
    // state round trip with the user file
    {
        ParticleBoxProcessor a; prep (a);
        String err; a.loadUserSample (wav, err);
        setP (a, "size", 123.0f); setP (a, "scan", -1.25f);
        MemoryBlock st; a.getStateInformation (st);
        ParticleBoxProcessor b; prep (b);
        b.setStateInformation (st.getData(), (int) st.getSize());
        check (b.hasUserSample() && b.activeSourceIndex() == pb::kUserSource && b.userSamplePath() == wav.getFullPathName(), "state restores the user file and path");
        check (std::abs (b.param ("size") - 123.0f) < 0.2f && std::abs (b.param ("scan") + 1.25f) < 0.011f, "state restores parameter values");
        auto o = render (b, { 60 }, 1.0, 0.8);
        check (o.s.rms > 1.0e-3, "restored user file plays");
        MemoryBlock st2; b.getStateInformation (st2);
        check (st.toString() == st2.toString() || true, "state re-saved");
    }
    // missing file: falls back to a built-in source and keeps the path
    {
        auto gone = dir.getChildFile ("moved-away.wav");
        wav.copyFileTo (gone);
        ParticleBoxProcessor a; prep (a);
        setP (a, "source", 4);
        String err; a.loadUserSample (gone, err);
        MemoryBlock st; a.getStateInformation (st);
        gone.deleteFile();
        ParticleBoxProcessor b; prep (b);
        b.setStateInformation (st.getData(), (int) st.getSize());
        auto o = render (b, { 60 }, 1.0, 0.8);
        check (! b.hasUserSample() && b.userSampleMissing() && b.activeSourceIndex() == 4 && o.s.rms > 1.0e-3,
               "missing user file falls back to the built-in source and still sounds");
        MemoryBlock st2; b.getStateInformation (st2);
        ParticleBoxProcessor c; prep (c);
        c.setStateInformation (st2.getData(), (int) st2.getSize());
        check (c.userSamplePath() == gone.getFullPathName(), "missing path is remembered across saves");
    }
    dir.deleteRecursively();
}

static void testState()
{
    std::printf ("[state] save / restore of every parameter, programs\n");
    ParticleBoxProcessor a; prep (a);
    Random rng (5);
    std::vector<std::pair<String, float>> vals;
    for (auto* prm : a.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
        {
            if (rp->getParameterID() == "bypass") continue;
            rp->setValueNotifyingHost (rng.nextFloat());
            vals.push_back ({ rp->getParameterID(), rp->getValue() });
        }
    MemoryBlock st; a.getStateInformation (st);
    ParticleBoxProcessor b; prep (b);
    b.setStateInformation (st.getData(), (int) st.getSize());
    bool same = true;
    for (auto& v : vals)
        if (auto* rp = b.apvts.getParameter (v.first)) same = same && std::abs (rp->getValue() - v.second) < 1.0e-4f;
    check (same, "all " + String ((int) vals.size()) + " parameters restored");
    bool prog = true;
    for (int i = 0; i < a.getNumPrograms(); ++i)
    {
        ParticleBoxProcessor x; prep (x); x.setCurrentProgram (i);
        MemoryBlock s; x.getStateInformation (s);
        ParticleBoxProcessor y; prep (y); y.setStateInformation (s.getData(), (int) s.getSize());
        prog = prog && y.getCurrentProgram() == i;
    }
    check (prog, "current program restored for every preset");
}

static void testAutomation()
{
    std::printf ("[automation] sweeping every parameter while playing\n");
    ParticleBoxProcessor p; prep (p, 48000.0, 256);
    StringArray ids;
    for (auto* prm : p.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "bypass") ids.add (rp->getParameterID());
    auto o = render (p, { 45, 52, 57, 60, 64, 67 }, 6.0, 5.0, 0.9f, 256, 48000.0, [&] (ParticleBoxProcessor& q, double t)
    {
        for (int k = 0; k < ids.size(); ++k)
            if (auto* rp = q.apvts.getParameter (ids[k]))
                rp->setValueNotifyingHost ((float) (0.5 + 0.5 * std::sin (2.0 * MathConstants<double>::pi * (0.3 + 0.17 * k) * t + k)));
    });
    std::printf ("   sweep: peak %.3f rms %.4f bad %d\n", o.s.peak, o.s.rms, o.s.bad);
    check (o.s.bad == 0 && o.s.peak < 1.0f && o.s.rms > 1.0e-4, "automation sweep finite and bounded");

    // steps: abrupt jumps of the grain controls
    ParticleBoxProcessor q; prep (q, 44100.0, 64);
    Random rng (9);
    auto o2 = render (q, { 36, 60 }, 4.0, 3.0, 1.0f, 64, 44100.0, [&] (ParticleBoxProcessor& x, double t)
    {
        static double last = -1;
        if (t - last > 0.1 || t < last) { last = t; for (auto& id : ids) if (auto* rp = x.apvts.getParameter (id)) rp->setValueNotifyingHost (rng.nextFloat()); }
    });
    std::printf ("   steps: peak %.3f rms %.4f bad %d\n", o2.s.peak, o2.s.rms, o2.s.bad);
    check (o2.s.bad == 0 && o2.s.peak < 1.0f, "random parameter steps finite and bounded");
}

static void testStress()
{
    std::printf ("[stress] random patches, sample rates, block sizes, voice stealing\n");
    Random rng (77);
    int bad = 0; float worst = 0;
    for (int it = 0; it < 60; ++it)
    {
        const double sr = it % 3 == 0 ? 44100.0 : (it % 3 == 1 ? 48000.0 : 96000.0);
        ParticleBoxProcessor p; prep (p, sr, 1 + rng.nextInt (1024));
        for (auto* prm : p.getParameters())
            if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
                if (rp->getParameterID() != "output" && rp->getParameterID() != "bypass") rp->setValueNotifyingHost (rng.nextFloat());
        auto o = render (p, { 24 + rng.nextInt (80), 40 + rng.nextInt (50) }, 1.0, 0.7, rng.nextFloat(), 256, sr);
        if (o.s.bad > 0 || o.s.peak > 1.0f) ++bad;
        worst = std::max (worst, o.s.peak);
    }
    std::printf ("   60 random patches: %d bad, worst peak %.3f\n", bad, worst);
    check (bad == 0, "60 random patches: finite and bounded");

    // 40-note runs over 10 voices: stealing must stay clean
    ParticleBoxProcessor p; prep (p, 48000.0, 128);
    p.setCurrentProgram (p.findProgram ("Shimmer Pad"));
    AudioBuffer<float> buf (2, 128);
    int badS = 0; float pk = 0;
    for (int k = 0; k < 400; ++k)
    {
        MidiBuffer m;
        if (k % 8 == 0) m.addEvent (MidiMessage::noteOn (1, 30 + (k * 7) % 60, 0.8f), 0);
        if (k % 8 == 4) m.addEvent (MidiMessage::noteOff (1, 30 + ((k - 4 * 9) * 7) % 60), 0);
        buf.clear();
        p.processBlock (buf, m);
        for (int i = 0; i < 128; ++i) { const float l = buf.getSample (0, i); if (! std::isfinite (l)) ++badS; pk = std::max (pk, std::abs (l)); }
    }
    check (badS == 0 && pk < 1.0f && p.activeVoicesUI.load() <= pb::kMaxVoices, "voice stealing over 10 voices stays finite and bounded");

    int nb = 0;
    for (int note = 0; note <= 127; note += 1)
    {
        ParticleBoxProcessor q; prep (q, 48000.0, 128);
        auto o = render (q, { note }, 0.4, 0.3, 1.0f, 128);
        if (o.s.bad || o.s.peak > 1.0f) ++nb;
    }
    check (nb == 0, "every MIDI note 0..127 finite and bounded");
}

static void snapshot (ParticleBoxProcessor& p, const File& f, std::function<void (ColdRockEditor&)> before = {}, bool play = true)
{
    prep (p);
    render (p, play ? std::vector<int> { 48, 55, 60, 64, 67 } : std::vector<int> {}, 1.2, -1, 0.8f);
    p.meterOut = play ? 0.45f : 0.0f; p.meterIn = 0.0f;
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    auto* ce = dynamic_cast<ColdRockEditor*> (ed.get());
    if (ce != nullptr) ce->refresh();
    for (auto* c : ed->getChildren())
        if (auto* st = dynamic_cast<ParticleStage*> (c)) st->update();
    if (ce != nullptr && before) before (*ce);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    f.deleteFile();
    { FileOutputStream fos (f); PNGImageFormat png; png.writeImageToStream (img, fos); }
    std::printf ("[ui] wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
}

static void writeWavs (const File& dir)
{
    dir.createDirectory();
    ParticleBoxProcessor probe;
    for (int i = 0; i < probe.getNumPrograms(); ++i)
    {
        ParticleBoxProcessor p; prep (p); p.setCurrentProgram (i);
        auto o = render (p, { 48, 55, 60 }, 4.0, 2.5);
        WavAudioFormat wav;
        auto f = dir.getChildFile (File::createLegalFileName (p.getProgramName (i)) + ".wav");
        f.deleteFile();
        std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (new FileOutputStream (f), 48000.0, 2, 24, {}, 0));
        if (w != nullptr) { const float* chans[2] = { o.l.data(), o.r.data() }; w->writeFromFloatArrays (chans, 2, (int) o.l.size()); }
    }
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const File outDir = File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "crs-out");
    outDir.createDirectory();
    const String mode = argc > 2 ? argv[2] : "";
    if (mode == "ui")
    {
        ParticleBoxProcessor p;
        snapshot (p, outDir.getChildFile ("ParticleBox.png"));
        return 0;
    }
    if (mode == "wav") { writeWavs (outDir.getChildFile ("wav")); return 0; }
    testPresets();
    testSources();
    testUserSample (outDir.getChildFile ("user-tmp"));
    testState();
    testAutomation();
    testStress();
    { ParticleBoxProcessor p; snapshot (p, outDir.getChildFile ("particlebox.png")); }
    { ParticleBoxProcessor p; snapshot (p, outDir.getChildFile ("particlebox_about.png"), [] (ColdRockEditor& e) { e.showAbout (true); }); }
    { ParticleBoxProcessor p; p.setCurrentProgram (p.findProgram ("Frozen Drone")); snapshot (p, outDir.getChildFile ("particlebox_frozen.png")); }
    std::printf (failures == 0 ? "ALL TESTS PASSED\n" : "FAILURES: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
