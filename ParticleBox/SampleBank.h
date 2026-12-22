#pragma once
// ParticleBox CR-810 built-in source bank: 12 synthesised stereo sources, generated once at start-up (no binary blobs,
// fully deterministic). Each source is stored at kBankRate and read with linear interpolation by the grain engine.
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <cmath>
#include <algorithm>

namespace pb
{
constexpr double kBankRate = 48000.0;
constexpr int kNumSources = 12;
constexpr int kUserSource = 12;          // the "source" choice index of a user-loaded file
constexpr float kTwoPi = 6.28318530717959f;

inline const juce::StringArray& sourceNames()
{
    static const juce::StringArray n { "GLASS HARP", "BOWED WIRE", "FELT PIANO", "WOOD MARIMBA", "BRASS BELL", "BREATH FLUTE",
                                       "RAIN & STATIC", "PLUCKED NYLON", "CHOIR VOWEL", "METALLIC SCRAPE", "WARM ORGAN", "PERCUSSIVE CLICK" };
    return n;
}

struct Sample
{
    std::vector<float> l, r;
    double rate = kBankRate;
    int length() const noexcept { return (int) l.size(); }

    inline void read (double pos, float& ol, float& orr) const noexcept
    {
        const int n = length();
        if (n < 2) { ol = orr = 0.0f; return; }
        if (pos < 0.0) pos = 0.0;
        if (pos > n - 1.001) pos = n - 1.001;
        const int i = (int) pos;
        const float f = (float) (pos - i);
        ol  = l[(size_t) i] + f * (l[(size_t) i + 1] - l[(size_t) i]);
        orr = r[(size_t) i] + f * (r[(size_t) i + 1] - r[(size_t) i]);
    }
};

namespace gen
{
struct Rng
{
    juce::uint32 s;
    explicit Rng (juce::uint32 seed) : s (seed * 2654435761u + 12345u) {}
    inline float uni() noexcept { s = s * 1664525u + 1013904223u; return (float) (s >> 8) * (1.0f / 16777216.0f); }
    inline float bi() noexcept { return uni() * 2.0f - 1.0f; }
};

inline float noteHz (float midi) { return 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f); }

// simple state-variable band-pass / low-pass used by several sources
struct SVF
{
    float ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0; }
    inline void tick (float x, float fc, float q, float fs, float& lp, float& bp) noexcept
    {
        const float g = std::tan (juce::MathConstants<float>::pi * std::min (fc, fs * 0.45f) / fs);
        const float k = 1.0f / q, a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        bp = v1; lp = v2;
    }
};

inline void normalise (Sample& s, float peak = 0.89f, float rmsTarget = 0.0f)
{
    const int n = s.length();
    if (n == 0) return;
    // remove DC and apply short fades so every source starts and ends in silence
    for (auto* ch : { &s.l, &s.r })
    {
        double m = 0; for (float v : *ch) m += v; m /= n;
        for (auto& v : *ch) v -= (float) m;
    }
    const int fadeIn = std::min (n / 4, (int) (0.002 * s.rate)), fadeOut = std::min (n / 3, (int) (0.08 * s.rate));
    for (int i = 0; i < fadeIn; ++i) { const float g = (float) i / (float) fadeIn; s.l[(size_t) i] *= g; s.r[(size_t) i] *= g; }
    for (int i = 0; i < fadeOut; ++i) { const float g = (float) i / (float) fadeOut; s.l[(size_t) (n - 1 - i)] *= g; s.r[(size_t) (n - 1 - i)] *= g; }
    float pk = 1.0e-9f; double sq = 0;
    for (int i = 0; i < n; ++i) { pk = std::max (pk, std::max (std::abs (s.l[(size_t) i]), std::abs (s.r[(size_t) i]))); sq += 0.5 * (s.l[(size_t) i] * s.l[(size_t) i] + s.r[(size_t) i] * s.r[(size_t) i]); }
    float g = peak / pk;
    if (rmsTarget > 0.0f)
    {
        const float rms = (float) std::sqrt (sq / n);
        g = std::min (g * 1.0f, rmsTarget / std::max (1.0e-9f, rms));
        // never exceed the peak ceiling
        g = std::min (g, 0.98f / pk);
    }
    for (int i = 0; i < n; ++i) { s.l[(size_t) i] *= g; s.r[(size_t) i] *= g; }
}

inline Sample make (double seconds)
{
    Sample s; s.rate = kBankRate;
    const size_t n = (size_t) (seconds * kBankRate);
    s.l.assign (n, 0.0f); s.r.assign (n, 0.0f);
    return s;
}

// additive struck / bowed tone with inharmonic partials
inline void addTone (Sample& s, double start, double dur, float f0, const std::vector<float>& ratios, const std::vector<float>& amps,
                     const std::vector<float>& decays, float attack, float amp, float pan, Rng& rng, float vibHz = 0.0f, float vibDepth = 0.0f,
                     bool sustain = false)
{
    const float fs = (float) s.rate;
    const int a = (int) (start * s.rate), b = std::min (s.length(), (int) ((start + dur) * s.rate));
    const float gl = std::cos ((pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi), gr = std::sin ((pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi);
    for (size_t p = 0; p < ratios.size(); ++p)
    {
        const float f = f0 * ratios[p];
        if (f > fs * 0.45f) continue;
        float ph = rng.uni();
        const float pa = amps[p], dec = decays[p];
        for (int i = a; i < b; ++i)
        {
            const float t = (float) (i - a) / fs;
            float env = std::min (1.0f, t / std::max (1.0e-4f, attack));
            env *= sustain ? (0.75f + 0.25f * std::exp (-t / dec)) : std::exp (-t / dec);
            const float vib = vibDepth > 0 ? vibDepth * std::sin (kTwoPi * vibHz * t) : 0.0f;
            ph += f * (1.0f + vib) / fs; if (ph >= 1.0f) ph -= 1.0f;
            const float v = amp * pa * env * std::sin (kTwoPi * ph);
            s.l[(size_t) i] += v * gl; s.r[(size_t) i] += v * gr;
        }
    }
}

// Karplus-Strong plucked string
inline void addPluck (Sample& s, double start, float f0, float decaySec, float bright, float amp, float pan, Rng& rng)
{
    const float fs = (float) s.rate;
    const int len = std::max (4, (int) std::round (fs / f0));
    std::vector<float> buf ((size_t) len);
    float lp = 0;
    for (int i = 0; i < len; ++i) { lp += bright * (rng.bi() - lp); buf[(size_t) i] = lp; }
    const float fb = std::pow (0.001f, 1.0f / (decaySec * f0));
    const int a = (int) (start * s.rate);
    const float gl = std::cos ((pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi), gr = std::sin ((pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi);
    int idx = 0; float prev = 0;
    for (int i = a; i < s.length(); ++i)
    {
        const float cur = buf[(size_t) idx];
        const int nx = idx + 1 >= len ? 0 : idx + 1;
        const float avg = 0.5f * (cur + buf[(size_t) nx]);
        buf[(size_t) idx] = fb * (0.35f * avg + 0.65f * (0.5f * (avg + prev)));
        prev = avg;
        idx = nx;
        s.l[(size_t) i] += amp * cur * gl; s.r[(size_t) i] += amp * cur * gr;
    }
}
} // namespace gen

inline Sample generateSource (int index)
{
    using namespace gen;
    const float fs = (float) kBankRate;
    Rng rng ((juce::uint32) (index + 1) * 7919u);
    Sample s;
    switch (index)
    {
        case 0: // Glass Harp: glassy struck tones, rising arpeggio phrases
        {
            s = make (3.6);
            const float notes[] = { 72, 76, 79, 83, 84, 79, 76, 88, 81, 77, 74, 86 };
            for (int k = 0; k < 12; ++k)
                addTone (s, 0.05 + 0.28 * k, 3.0, noteHz (notes[k]), { 1.0f, 2.76f, 5.40f, 8.93f }, { 1.0f, 0.35f, 0.16f, 0.06f },
                         { 1.6f, 0.7f, 0.3f, 0.12f }, 0.002f, 0.5f, (k % 2 ? 0.35f : -0.35f), rng);
            break;
        }
        case 1: // Bowed Wire: sustained bowed tones with slow vibrato and bow noise
        {
            s = make (4.0);
            const float notes[] = { 50, 57, 53, 60 };
            for (int k = 0; k < 4; ++k)
            {
                std::vector<float> ratios, amps, dec;
                for (int h = 1; h <= 18; ++h) { ratios.push_back ((float) h); amps.push_back (1.0f / std::pow ((float) h, 1.05f)); dec.push_back (3.0f); }
                addTone (s, 0.02 + 0.95 * k, 1.3, noteHz (notes[k]), ratios, amps, dec, 0.12f, 0.3f, k % 2 ? 0.3f : -0.3f, rng, 5.1f, 0.004f, true);
            }
            SVF f1, f2; float lp, bp;
            for (int i = 0; i < s.length(); ++i)
            {
                f1.tick (rng.bi(), 2600.0f, 3.0f, fs, lp, bp); s.l[(size_t) i] += 0.05f * bp;
                f2.tick (rng.bi(), 2900.0f, 3.0f, fs, lp, bp); s.r[(size_t) i] += 0.05f * bp;
            }
            break;
        }
        case 2: // Felt Piano: soft hammered notes, muffled top
        {
            s = make (4.0);
            const float notes[] = { 48, 55, 60, 64, 67, 62, 58, 65 };
            for (int k = 0; k < 8; ++k)
            {
                std::vector<float> ratios, amps, dec;
                for (int h = 1; h <= 10; ++h)
                {
                    ratios.push_back ((float) h * std::sqrt (1.0f + 0.0004f * (float) (h * h)));
                    amps.push_back (1.0f / std::pow ((float) h, 2.1f));
                    dec.push_back (2.4f / (1.0f + 0.6f * (float) h) * (notes[k] < 55 ? 1.4f : 1.0f));
                }
                addTone (s, 0.03 + 0.47 * k, 3.5, noteHz (notes[k]), ratios, amps, dec, 0.006f, 0.6f, (rng.bi()) * 0.3f, rng);
            }
            break;
        }
        case 3: // Wood Marimba: wooden bar modes
        {
            s = make (3.2);
            const float notes[] = { 60, 64, 67, 72, 69, 65, 62, 71, 74, 67 };
            for (int k = 0; k < 10; ++k)
                addTone (s, 0.02 + 0.3 * k, 1.5, noteHz (notes[k]), { 1.0f, 3.98f, 9.2f, 16.0f }, { 1.0f, 0.28f, 0.09f, 0.05f },
                         { 0.55f, 0.16f, 0.05f, 0.02f }, 0.0015f, 0.7f, (k % 3 - 1) * 0.4f, rng);
            break;
        }
        case 4: // Brass Bell: inharmonic bell partials with slow beating
        {
            s = make (4.5);
            const float notes[] = { 60, 67, 63 };
            for (int k = 0; k < 3; ++k)
            {
                addTone (s, 0.02 + 1.45 * k, 4.0, noteHz (notes[k]), { 0.5f, 1.0f, 1.19f, 1.51f, 2.0f, 2.51f, 2.66f, 3.01f, 4.17f, 5.43f },
                         { 0.6f, 1.0f, 0.7f, 0.5f, 0.6f, 0.35f, 0.3f, 0.25f, 0.15f, 0.1f },
                         { 4.0f, 3.2f, 2.6f, 2.0f, 1.8f, 1.2f, 1.0f, 0.8f, 0.4f, 0.25f }, 0.001f, 0.5f, -0.25f, rng);
                addTone (s, 0.02 + 1.45 * k, 4.0, noteHz (notes[k]) * 1.004f, { 1.0f, 2.0f, 2.51f }, { 0.5f, 0.3f, 0.2f }, { 3.0f, 1.6f, 1.1f }, 0.001f, 0.5f, 0.3f, rng);
            }
            break;
        }
        case 5: // Breath Flute: airy blown tone, breath noise, gentle phrases
        {
            s = make (4.0);
            const float notes[] = { 67, 69, 72, 71, 67, 64 };
            for (int k = 0; k < 6; ++k)
                addTone (s, 0.02 + 0.64 * k, 0.8, noteHz (notes[k]), { 1.0f, 2.0f, 3.0f, 4.0f }, { 1.0f, 0.22f, 0.08f, 0.03f },
                         { 2.0f, 2.0f, 2.0f, 2.0f }, 0.07f, 0.45f, 0.0f, rng, 5.4f, 0.006f, true);
            SVF f1, f2; float lp, bp;
            for (int i = 0; i < s.length(); ++i)
            {
                const float t = (float) i / fs;
                const float swell = 0.6f + 0.4f * std::sin (kTwoPi * 0.8f * t);
                f1.tick (rng.bi(), 3200.0f, 0.9f, fs, lp, bp); s.l[(size_t) i] += 0.22f * swell * bp;
                f2.tick (rng.bi(), 3600.0f, 0.9f, fs, lp, bp); s.r[(size_t) i] += 0.22f * swell * bp;
            }
            break;
        }
        case 6: // Rain & Static: droplets over broadband hiss and crackle
        {
            s = make (4.0);
            SVF f1, f2; float lp, bp;
            for (int i = 0; i < s.length(); ++i)
            {
                f1.tick (rng.bi(), 7000.0f, 0.6f, fs, lp, bp); s.l[(size_t) i] += 0.25f * (0.5f * bp + 0.5f * lp) + (rng.uni() > 0.9993f ? 0.8f * rng.bi() : 0.0f);
                f2.tick (rng.bi(), 6500.0f, 0.6f, fs, lp, bp); s.r[(size_t) i] += 0.25f * (0.5f * bp + 0.5f * lp) + (rng.uni() > 0.9993f ? 0.8f * rng.bi() : 0.0f);
            }
            for (int d = 0; d < 90; ++d)
            {
                const double st = rng.uni() * 3.9;
                const float fd = 900.0f + 3800.0f * rng.uni();
                addTone (s, st, 0.12, fd, { 1.0f, 1.5f }, { 1.0f, 0.3f }, { 0.018f + 0.03f * rng.uni(), 0.01f }, 0.0008f, 0.6f, rng.bi() * 0.9f, rng);
            }
            break;
        }
        case 7: // Plucked Nylon: warm nylon-string plucks
        {
            s = make (3.6);
            const float notes[] = { 52, 59, 64, 67, 71, 64, 55, 62, 67 };
            for (int k = 0; k < 9; ++k)
                addPluck (s, 0.02 + 0.38 * k, noteHz (notes[k]), 1.6f, 0.25f, 0.6f, (k % 2 ? 0.25f : -0.25f), rng);
            break;
        }
        case 8: // Choir Vowel: formant-filtered pulse choir, vowels morphing
        {
            s = make (4.0);
            SVF fa[3], fb[3];
            const float F[3][3] = { { 700, 1220, 2600 }, { 400, 1900, 2550 }, { 300, 870, 2240 } }; // ah, ee, oo
            float ph1 = 0, ph2 = 0, ph3 = 0;
            for (int i = 0; i < s.length(); ++i)
            {
                const float t = (float) i / fs;
                const float vib = 1.0f + 0.006f * std::sin (kTwoPi * 5.2f * t);
                ph1 += 196.0f * vib / fs; if (ph1 >= 1) ph1 -= 1;
                ph2 += 246.9f * vib / fs; if (ph2 >= 1) ph2 -= 1;
                ph3 += 293.7f / fs; if (ph3 >= 1) ph3 -= 1;
                const float src = (ph1 - 0.5f) + 0.8f * (ph2 - 0.5f) + 0.6f * (ph3 - 0.5f);
                const float m = 0.5f + 0.5f * std::sin (kTwoPi * 0.23f * t);      // vowel morph position
                const int v0 = m < 0.5f ? 0 : 1, v1 = v0 + 1;
                const float mv = m < 0.5f ? m * 2.0f : (m - 0.5f) * 2.0f;
                float ol = 0, orr = 0, lp, bp;
                for (int k = 0; k < 3; ++k)
                {
                    const float fc = F[v0][k] + mv * (F[v1][k] - F[v0][k]);
                    const float g = k == 0 ? 1.0f : (k == 1 ? 0.6f : 0.3f);
                    fa[k].tick (src, fc, 7.0f, fs, lp, bp); ol += g * bp;
                    fb[k].tick (src, fc * 1.01f, 7.0f, fs, lp, bp); orr += g * bp;
                }
                s.l[(size_t) i] = ol; s.r[(size_t) i] = orr;
            }
            break;
        }
        case 9: // Metallic Scrape: scraping noise through ringing metal resonances
        {
            s = make (3.6);
            SVF a[4], b[4];
            const float fc[4] = { 1230, 2170, 3460, 5230 };
            for (int i = 0; i < s.length(); ++i)
            {
                const float t = (float) i / fs;
                const float scrape = rng.bi() * (0.4f + 0.6f * std::abs (std::sin (kTwoPi * 0.7f * t)));
                float lp, bp, ol = 0, orr = 0;
                for (int k = 0; k < 4; ++k)
                {
                    a[k].tick (scrape, fc[k] * (1.0f + 0.02f * std::sin (kTwoPi * 0.31f * t + (float) k)), 28.0f, fs, lp, bp); ol += bp;
                    b[k].tick (scrape, fc[k] * 1.013f, 28.0f, fs, lp, bp); orr += bp;
                }
                s.l[(size_t) i] = ol; s.r[(size_t) i] = orr;
            }
            break;
        }
        case 10: // Warm Organ: drawbar organ chord with slow rotary movement
        {
            s = make (4.0);
            const float notes[] = { 48, 55, 60, 64, 67, 71 };
            for (float nn : notes)
                addTone (s, 0.0, 4.0, noteHz (nn), { 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f }, { 0.7f, 1.0f, 0.7f, 0.5f, 0.35f, 0.2f, 0.15f },
                         { 5, 5, 5, 5, 5, 5, 5 }, 0.03f, 0.16f, 0.0f, rng, 0.0f, 0.0f, true);
            for (int i = 0; i < s.length(); ++i)
            {
                const float t = (float) i / fs;
                const float rot = std::sin (kTwoPi * 0.9f * t);
                s.l[(size_t) i] *= 0.8f + 0.2f * rot; s.r[(size_t) i] *= 0.8f - 0.2f * rot;
            }
            break;
        }
        default: // Percussive Click: dry clicks, ticks and small wooden taps
        {
            s = make (3.0);
            for (int k = 0; k < 40; ++k)
            {
                const double st = 0.01 + 0.073 * k + 0.01 * rng.uni();
                const float f = 600.0f + 3000.0f * rng.uni();
                addTone (s, st, 0.05, f, { 1.0f, 2.3f, 4.1f }, { 1.0f, 0.5f, 0.3f }, { 0.006f + 0.012f * rng.uni(), 0.004f, 0.002f }, 0.0004f, 0.8f, rng.bi() * 0.7f, rng);
            }
            break;
        }
    }
    const bool noisy = index == 6 || index == 9;
    normalise (s, 0.89f, noisy ? 0.16f : 0.0f);
    return s;
}
} // namespace pb
