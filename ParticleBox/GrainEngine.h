#pragma once
// ParticleBox CR-810 polyphonic granular engine: 10 voices, each spawning windowed grains from the active source.
// Real-time safe: all grain slots are allocated at construction, every continuous parameter is smoothed per sample,
// denormals are flushed, outputs are bounded.
#include "SampleBank.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace pb
{
constexpr int kMaxVoices = 10;
constexpr int kGrainsPerVoice = 48;
constexpr int kVisGrains = 64;

inline float clamp01 (float x) noexcept { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
inline float flushD (float x) noexcept { return std::abs (x) < 1.0e-18f ? 0.0f : x; }

struct Settings
{
    float position = 0.3f;     // 0..1
    float spray = 0.1f;        // 0..1
    float sizeMs = 90.0f;      // 8..400
    float density = 30.0f;     // grains / second
    float scan = 0.5f;         // -2..2
    float window = 0.0f;       // 0 Hann .. 1 sharp trapezoid
    float reverse = 0.0f;      // 0..1 probability
    float root = 60.0f;        // MIDI note the source plays at original pitch
    float detune = 0.0f;       // cents
    float jitter = 0.0f;       // 0..1
    float sub = 0.0f;          // 0..1
    int   filterType = 0;      // 0 LP, 1 BP, 2 HP
    float cutoff = 1.0f;       // 0..1 (log mapped)
    float resonance = 0.1f;    // 0..1
    float filterEnv = 0.0f;    // -1..1
    float attack = 0.01f, decay = 0.3f, sustain = 0.8f, release = 0.5f;   // seconds / 0..1
    float spread = 0.4f;       // 0..1
    float velocity = 0.6f;     // 0..1
};

// grain playheads published for the waveform display
struct GrainVis
{
    std::atomic<float> pos[kVisGrains] {};
    std::atomic<float> amp[kVisGrains] {};
    std::atomic<int> count { 0 };
    std::atomic<float> scanPos { 0.0f };
};

struct Grain
{
    bool active = false;
    double pos = 0.0;        // source position in source samples
    double inc = 1.0;        // source samples per output sample (signed)
    float age = 0.0f;        // output samples since start
    float len = 1.0f;        // grain length in output samples
    float gl = 0.707f, gr = 0.707f;
};

enum class EnvStage { idle, attack, decay, sustain, release };

struct Voice
{
    bool active = false, held = false, sustained = false;
    int note = -1;
    float vel = 1.0f;
    juce::uint64 started = 0, released = 0;
    EnvStage stage = EnvStage::idle;
    float env = 0.0f, relFrom = 0.0f, relT = 0.0f;
    double scan = 0.0;            // 0..1
    float spawnAcc = 0.0f;
    float bend = 0.0f;
    float subPhase = 0.0f;
    float pitchRatio = 1.0f;      // smoothed
    // filter (TPT SVF), stereo
    float ic1[2] {}, ic2[2] {};
    Grain grains[kGrainsPerVoice];
    juce::Random rng { 1 };
};

class Engine
{
public:
    Engine()
    {
        for (int v = 0; v < kMaxVoices; ++v) voices[(size_t) v].rng.setSeed ((juce::int64) (v + 1) * 104729);
    }

    void prepare (double hostRate)
    {
        fs = (float) hostRate;
        smoothC = 1.0f - std::exp (-1.0f / (0.015f * fs));
        reset();
    }

    void reset()
    {
        for (auto& v : voices) kill (v);
        sustainDown = false;
        counter = 0;
        if (vis != nullptr) { vis->count.store (0); }
    }

    void setSource (const Sample* s) noexcept { source = s; }

    void noteOn (int note, float vel) noexcept
    {
        Voice* v = nullptr;
        for (auto& c : voices) if (! c.active) { v = &c; break; }
        if (v == nullptr)
        {
            // steal: prefer the oldest released voice, otherwise the oldest voice
            Voice* best = nullptr;
            for (auto& c : voices) if (c.stage == EnvStage::release && (best == nullptr || c.released < best->released)) best = &c;
            if (best == nullptr) for (auto& c : voices) if (best == nullptr || c.started < best->started) best = &c;
            v = best;
        }
        if (v == nullptr) return;
        const bool wasActive = v->active;
        v->active = true; v->held = true; v->sustained = false;
        v->note = note; v->vel = clamp01 (vel);
        v->started = ++counter;
        v->stage = EnvStage::attack;
        if (! wasActive) v->env = 0.0f;
        v->scan = clamp01 (set.position);
        v->spawnAcc = 1.0e9f;   // first grain immediately
        v->bend = bendSemis;
        if (! wasActive)
        {
            v->ic1[0] = v->ic1[1] = v->ic2[0] = v->ic2[1] = 0.0f;
            v->subPhase = 0.0f;
            for (auto& g : v->grains) g.active = false;
            v->pitchRatio = targetRatio (*v);
        }
    }

    void noteOff (int note) noexcept
    {
        for (auto& v : voices)
            if (v.active && v.held && v.note == note)
            {
                v.held = false;
                if (sustainDown) v.sustained = true;
                else startRelease (v);
            }
    }

    void setSustain (bool down) noexcept
    {
        sustainDown = down;
        if (! down)
            for (auto& v : voices) if (v.sustained && ! v.held) { v.sustained = false; startRelease (v); }
    }

    void allNotesOff() noexcept { for (auto& v : voices) if (v.active) { v.held = false; v.sustained = false; startRelease (v); } }
    void allSoundOff() noexcept { for (auto& v : voices) kill (v); }
    void setBend (float semis) noexcept { bendSemis = semis; }
    bool noteSounding (int note) const noexcept { for (auto& v : voices) if (v.active && v.note == note) return true; return false; }
    bool voiceActive (int i) const noexcept { return voices[(size_t) i].active; }
    float voiceLevel (int i) const noexcept { return voices[(size_t) i].active ? voices[(size_t) i].env : 0.0f; }
    int activeVoices() const noexcept { int c = 0; for (auto& v : voices) if (v.active) ++c; return c; }

    Settings set;
    GrainVis* vis = nullptr;

    void render (float* L, float* R, int n) noexcept
    {
        // block-rate targets
        const float tPos = clamp01 (set.position), tSpray = clamp01 (set.spray);
        const float tSize = juce::jlimit (8.0f, 400.0f, set.sizeMs) * 0.001f * fs;
        const float tDens = juce::jlimit (0.5f, 400.0f, set.density);
        const float tScan = juce::jlimit (-2.0f, 2.0f, set.scan);
        const float tWin = clamp01 (set.window);
        for (int i = 0; i < n; ++i)
        {
            sPos += (tPos - sPos) * smoothC; sSpray += (tSpray - sSpray) * smoothC; sSize += (tSize - sSize) * smoothC;
            sDens += (tDens - sDens) * smoothC; sScan += (tScan - sScan) * smoothC; sWin += (tWin - sWin) * smoothC;
            float ol = 0.0f, orr = 0.0f;
            for (auto& v : voices)
                if (v.active) renderVoice (v, ol, orr);
            L[i] = ol; R[i] = orr;
        }
        publishVis();
    }

private:
    static void kill (Voice& v) noexcept
    {
        v.active = false; v.held = false; v.sustained = false; v.stage = EnvStage::idle; v.env = 0.0f; v.note = -1;
        for (auto& g : v.grains) g.active = false;
    }
    static void startRelease (Voice& v) noexcept { v.stage = EnvStage::release; v.relFrom = v.env; v.relT = 0.0f; v.released = v.started; }

    float targetRatio (const Voice& v) const noexcept
    {
        const float semis = (float) v.note - set.root + set.detune * 0.01f + bendSemis;
        return std::pow (2.0f, semis / 12.0f);
    }

    inline void spawn (Voice& v) noexcept
    {
        if (source == nullptr || source->length() < 4) return;
        Grain* g = nullptr;
        Grain* oldest = nullptr;
        for (auto& c : v.grains)
        {
            if (! c.active) { g = &c; break; }
            if (oldest == nullptr || c.age / c.len > oldest->age / oldest->len) oldest = &c;
        }
        if (g == nullptr) g = oldest;
        const int n = source->length();
        const float len = std::max (16.0f, sSize);
        const bool rev = v.rng.nextFloat() < set.reverse;
        const float jit = set.jitter * 0.6f * (v.rng.nextFloat() * 2.0f - 1.0f);   // up to +-60 cents
        const double ratio = (double) v.pitchRatio * std::pow (2.0, jit / 12.0) * source->rate / (double) fs;
        const double span = (double) len * ratio;                                     // source samples covered by the grain
        double start = v.scan * (double) (n - 1);
        start += (double) sSpray * (double) n * 0.5 * (double) (v.rng.nextFloat() * 2.0f - 1.0f);
        // keep the grain inside the source: shift it so the whole read range fits when possible
        if (rev) { if (start - span < 0.0) start = span; if (start > n - 1) start = n - 1; if (start - span < 0.0) start = std::min ((double) n - 1, span); }
        else     { if (start + span > n - 1) start = (double) (n - 1) - span; if (start < 0.0) start = 0.0; }
        g->active = true;
        g->pos = start;
        g->inc = rev ? -ratio : ratio;
        g->age = 0.0f;
        g->len = len;
        const float pan = clamp01 (set.spread) * (v.rng.nextFloat() * 2.0f - 1.0f);
        g->gl = std::cos ((pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi) * 1.41421356f;
        g->gr = std::sin ((pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi) * 1.41421356f;
    }

    inline float windowAt (float p) const noexcept
    {
        // Hann
        const float hann = 0.5f - 0.5f * std::cos (kTwoPi * p);
        // sharp trapezoid (Tukey, 8% edges)
        const float e = 0.08f;
        float trap = 1.0f;
        if (p < e) trap = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * p / e);
        else if (p > 1.0f - e) trap = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (1.0f - p) / e);
        return hann + sWin * (trap - hann);
    }

    inline void renderVoice (Voice& v, float& outL, float& outR) noexcept
    {
        // ---- amplitude envelope (linear attack, exponential decay / release)
        const float aA = std::max (0.0005f, set.attack), aD = std::max (0.005f, set.decay), aR = std::max (0.005f, set.release);
        switch (v.stage)
        {
            case EnvStage::attack:
                v.env += 1.0f / (aA * fs);
                if (v.env >= 1.0f) { v.env = 1.0f; v.stage = EnvStage::decay; }
                break;
            case EnvStage::decay:
            {
                const float c = std::exp (-1.0f / (aD * fs * 0.35f));
                v.env = set.sustain + (v.env - set.sustain) * c;
                if (std::abs (v.env - set.sustain) < 1.0e-4f) { v.env = set.sustain; v.stage = EnvStage::sustain; }
                break;
            }
            case EnvStage::sustain: v.env = set.sustain; break;
            case EnvStage::release:
            {
                v.relT += 1.0f / (aR * fs);
                const float x = std::min (1.0f, v.relT);
                v.env = v.relFrom * (1.0f - x) * (1.0f - x) * std::exp (-3.0f * x);
                if (v.relT >= 1.0f) { kill (v); return; }
                break;
            }
            case EnvStage::idle: break;
        }

        // ---- scan position drift
        if (source != nullptr && source->length() > 1)
        {
            const double lenSec = (double) source->length() / source->rate;
            v.scan += (double) sScan / (lenSec * (double) fs);
            if (std::abs (sScan) < 1.0e-4f)
            {
                // frozen: follow the Position knob slowly so moving it still moves the cloud
                v.scan += ((double) sPos - v.scan) * (double) smoothC * 0.25;
            }
            while (v.scan > 1.0) v.scan -= 1.0;
            while (v.scan < 0.0) v.scan += 1.0;
        }

        // ---- pitch smoothing
        v.pitchRatio += (targetRatio (v) - v.pitchRatio) * smoothC * 0.5f;

        // ---- spawn grains
        v.spawnAcc += sDens / fs;
        if (v.spawnAcc >= 1.0f)
        {
            v.spawnAcc -= std::floor (v.spawnAcc);
            spawn (v);
        }

        // ---- render grains
        float gl = 0.0f, gr = 0.0f;
        if (source != nullptr)
        {
            const int n = source->length();
            for (auto& g : v.grains)
            {
                if (! g.active) continue;
                const float p = g.age / g.len;
                if (p >= 1.0f || g.pos < 0.0 || g.pos > n - 1) { g.active = false; continue; }
                float a, b;
                source->read (g.pos, a, b);
                const float w = windowAt (p);
                gl += a * w * g.gl; gr += b * w * g.gr;
                g.pos += g.inc;
                g.age += 1.0f;
            }
        }
        // overlap normalisation: expected concurrent grains = density * size
        const float overlap = sDens * sSize / fs;
        const float norm = 1.0f / std::sqrt (std::max (1.0f, overlap * 0.5f));
        gl *= norm; gr *= norm;

        // ---- sub oscillator (one octave below the played note)
        if (set.sub > 0.0005f)
        {
            const float f = 440.0f * std::pow (2.0f, ((float) v.note - 69.0f + bendSemis - 12.0f) / 12.0f);
            v.subPhase += f / fs; if (v.subPhase >= 1.0f) v.subPhase -= 1.0f;
            const float sub = std::sin (kTwoPi * v.subPhase) * set.sub * 0.9f;
            gl += sub; gr += sub;
        }

        // ---- multimode filter with envelope
        {
            const float envMod = set.filterEnv * v.env;
            float c01 = clamp01 (set.cutoff + envMod * 0.9f);
            const float fc = 30.0f * std::pow (600.0f, c01);          // 30 Hz .. 18 kHz
            const float q = 0.55f + 9.0f * set.resonance * set.resonance;
            const float gg = std::tan (juce::MathConstants<float>::pi * std::min (fc, fs * 0.45f) / fs);
            const float k = 1.0f / q, a1 = 1.0f / (1.0f + gg * (gg + k)), a2 = gg * a1, a3 = gg * a2;
            float in[2] = { gl, gr }, o[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float v3 = in[ch] - v.ic2[ch];
                const float v1 = a1 * v.ic1[ch] + a2 * v3;
                const float v2 = v.ic2[ch] + a2 * v.ic1[ch] + a3 * v3;
                v.ic1[ch] = flushD (2 * v1 - v.ic1[ch]); v.ic2[ch] = flushD (2 * v2 - v.ic2[ch]);
                if (set.filterType == 1) o[ch] = v1 * std::min (2.0f, 0.8f + 0.25f * q);
                else if (set.filterType == 2) o[ch] = in[ch] - k * v1 - v2;
                else o[ch] = v2;
            }
            gl = o[0]; gr = o[1];
        }

        const float vg = v.env * (1.0f - set.velocity + set.velocity * v.vel) * 0.8f;
        gl *= vg; gr *= vg;
        if (! std::isfinite (gl) || ! std::isfinite (gr)) { gl = gr = 0.0f; kill (v); }
        outL += gl; outR += gr;
    }

    void publishVis() noexcept
    {
        if (vis == nullptr) return;
        int c = 0;
        float scanShown = sPos;
        bool haveScan = false;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            if (! haveScan) { scanShown = (float) v.scan; haveScan = true; }
            for (auto& g : v.grains)
            {
                if (! g.active || c >= kVisGrains) continue;
                const float p = g.age / g.len;
                const int n = source != nullptr ? source->length() : 1;
                vis->pos[c].store ((float) (g.pos / std::max (1, n - 1)), std::memory_order_relaxed);
                vis->amp[c].store (windowAt (juce::jlimit (0.0f, 1.0f, p)) * v.env, std::memory_order_relaxed);
                ++c;
            }
        }
        vis->scanPos.store (scanShown, std::memory_order_relaxed);
        vis->count.store (c, std::memory_order_release);
    }

    std::array<Voice, kMaxVoices> voices;
    const Sample* source = nullptr;
    float fs = 48000.0f, smoothC = 0.002f;
    float sPos = 0.3f, sSpray = 0.1f, sSize = 4000.0f, sDens = 30.0f, sScan = 0.5f, sWin = 0.0f;
    float bendSemis = 0.0f;
    bool sustainDown = false;
    juce::uint64 counter = 0;
};
} // namespace pb
