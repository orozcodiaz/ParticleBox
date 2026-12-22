#pragma once
// Windchest's output stage at the host rate: a warm drive (tanh, blended in), a lush stereo delay (cross-fed,
// damped, slowly modulated; the time glides, so moving it never clicks) and SPACE, a stereo room / plate (allpass
// diffusers into a four-line feedback delay network). No allocation after prepare().
#include <vector>
#include <cmath>
#include <algorithm>
#include <algorithm>

namespace space
{
constexpr float kTwoPi = 6.28318530717959f;
inline float sclamp (float x, float lo, float hi) noexcept { return x >= lo ? (x <= hi ? x : hi) : lo; }
inline float flush (float x) noexcept { return std::abs (x) < 1.0e-18f ? 0.0f : x; }

struct Line
{
    std::vector<float> buf; int pos = 0, len = 1;
    void prepare (int samples) { len = std::max (1, samples); buf.assign ((size_t) len, 0.0f); pos = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
    inline float read() const noexcept { return buf[(size_t) pos]; }
    inline void write (float x) noexcept { buf[(size_t) pos] = flush (x); if (++pos >= len) pos = 0; }
    // fractional read d samples behind the write head (1 <= d < len)
    inline float readAt (float d) const noexcept
    {
        d = sclamp (d, 1.0f, (float) (len - 2));
        float rp = (float) pos - d; if (rp < 0.0f) rp += (float) len;
        const int i0 = std::min (len - 1, (int) rp); const int i1 = i0 + 1 >= len ? 0 : i0 + 1; const float fr = rp - (float) i0;
        return buf[(size_t) i0] + fr * (buf[(size_t) i1] - buf[(size_t) i0]);
    }
};

struct Allpass
{
    Line l; float g = 0.6f;
    inline float process (float x) noexcept { const float d = l.read(); const float v = x + g * d; l.write (v); return d - g * v; }
};

class Space
{
public:
    void prepare (double sr)
    {
        fs = (float) sr;
        const float ms[4] = { 31.7f, 37.9f, 43.3f, 49.1f };
        for (int i = 0; i < 4; ++i) { lines[i].prepare ((int) (ms[i] * 0.001f * fs)); lenSec[i] = (float) lines[i].len / fs; }
        const float apMs[4] = { 4.77f, 3.59f, 5.31f, 2.73f };
        for (int i = 0; i < 4; ++i) { ap[i].l.prepare (std::max (1, (int) (apMs[i] * 0.001f * fs))); ap[i].g = 0.62f; }
        dl[0].prepare ((int) (2.3f * fs) + 8); dl[1].prepare ((int) (2.3f * fs) + 8);
        dampC = 1.0f - std::exp (-kTwoPi * 5200.0f / fs);
        dlDampC = 1.0f - std::exp (-kTwoPi * 3800.0f / fs);
        hpC = 1.0f - std::exp (-kTwoPi * 90.0f / fs);
        slewC = 1.0f - std::exp (-1.0f / (0.04f * fs));
        timeC = 1.0f - std::exp (-1.0f / (0.25f * fs));
        lfoInc = 0.23f / fs;
        reset();
    }
    void reset()
    {
        for (auto& l : lines) l.reset();
        for (auto& a : ap) a.l.reset();
        dl[0].reset(); dl[1].reset();
        for (auto& d : damp) d = 0.0f;
        hpL = hpR = dmL = dmR = 0.0f; lfo = 0.0f;
    }
    void setTargets (float mix01, float size01, float drive01, float delay01, float delayMs, float fb01, bool snap)
    {
        tMix = sclamp (mix01, 0.0f, 1.0f); tDrive = sclamp (drive01, 0.0f, 1.0f);
        tDl = sclamp (delay01, 0.0f, 1.0f); tFb = sclamp (fb01, 0.0f, 0.95f) * 0.92f;
        tTime = sclamp (delayMs, 20.0f, 2000.0f) * 0.001f * fs;
        const float s = sclamp (size01, 0.0f, 1.0f);
        const float rt = 0.4f + 9.6f * s * s;
        for (int i = 0; i < 4; ++i) tG[i] = std::pow (10.0f, -3.0f * lenSec[i] / rt);
        if (snap) { mix = tMix; drive = tDrive; dlMix = tDl; fb = tFb; time = tTime; for (int i = 0; i < 4; ++i) gfb[i] = tG[i]; }
    }
    inline void process (float& L, float& R) noexcept
    {
        mix += (tMix - mix) * slewC; drive += (tDrive - drive) * slewC; dlMix += (tDl - dlMix) * slewC; fb += (tFb - fb) * slewC;
        time += (tTime - time) * timeC;
        for (int i = 0; i < 4; ++i) gfb[i] += (tG[i] - gfb[i]) * slewC;
        if (drive > 1.0e-5f)
        {
            const float g = 1.0f + 5.0f * drive, comp = 1.0f / std::sqrt (g);
            L += drive * (std::tanh (g * L) * comp * 1.3f - L);
            R += drive * (std::tanh (g * R) * comp * 1.3f - R);
        }
        lfo += lfoInc; if (lfo >= 1.0f) lfo -= 1.0f;
        const float wob = 0.0015f * fs * std::sin (kTwoPi * lfo);
        const float a = dl[0].readAt (time + wob), b = dl[1].readAt (time * 1.07f - wob + 0.003f * fs);
        dmL += (a - dmL) * dlDampC; dmR += (b - dmR) * dlDampC;
        dl[0].write (sclamp (L * 0.7f + fb * (0.35f * dmL + 0.65f * dmR), -4.0f, 4.0f));
        dl[1].write (sclamp (R * 0.7f + fb * (0.35f * dmR + 0.65f * dmL), -4.0f, 4.0f));
        L += dlMix * dmL; R += dlMix * dmR;
        const float inL = ap[1].process (ap[0].process (L)), inR = ap[3].process (ap[2].process (R));
        float d[4];
        for (int i = 0; i < 4; ++i) d[i] = lines[i].read();
        const float h0 = d[0] + d[1], h1 = d[0] - d[1], h2 = d[2] + d[3], h3 = d[2] - d[3];
        float m[4] = { 0.5f * (h0 + h2), 0.5f * (h1 + h3), 0.5f * (h0 - h2), 0.5f * (h1 - h3) };
        for (int i = 0; i < 4; ++i)
        {
            damp[i] += (m[i] - damp[i]) * dampC;
            const float in = (i % 2 == 0 ? inL : inR) * 0.5f;
            lines[i].write (sclamp (damp[i] * gfb[i] + in, -8.0f, 8.0f));
        }
        float wl = 0.6f * (d[0] + d[2]), wr = 0.6f * (d[1] + d[3]);
        hpL += (wl - hpL) * hpC; hpR += (wr - hpR) * hpC;
        wl -= hpL; wr -= hpR;
        const float dryG = 1.0f - 0.45f * mix;
        L = L * dryG + wl * mix;
        R = R * dryG + wr * mix;
        if (! std::isfinite (L) || ! std::isfinite (R)) { L = R = 0.0f; reset(); }
    }

private:
    float fs = 48000.0f, lenSec[4] {}, dampC = 0.5f, dlDampC = 0.5f, hpC = 0.01f, slewC = 0.001f, timeC = 0.001f, lfo = 0.0f, lfoInc = 0.0f;
    Line lines[4]; Allpass ap[4]; Line dl[2];
    float damp[4] {}, gfb[4] {}, tG[4] {}, hpL = 0.0f, hpR = 0.0f, dmL = 0.0f, dmR = 0.0f;
    float mix = 0.0f, tMix = 0.0f, drive = 0.0f, tDrive = 0.0f, dlMix = 0.0f, tDl = 0.0f, fb = 0.0f, tFb = 0.0f, time = 9600.0f, tTime = 9600.0f;
};
} // namespace space
