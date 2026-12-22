#pragma once
// Cold Rock Software DSP building blocks (identical in every plugin repo's Shared/)
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace crs
{
constexpr float kPi    = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline bool same (float a, float b) noexcept { return ! (a < b) && ! (b < a); }   // exact compare without -Wfloat-equal
inline float rnd01 (uint32_t& s) { s = s * 1664525u + 1013904223u; return (float) (s >> 8) / 16777216.0f; }

//==============================================================================
// Power-of-two circular delay line with linear and 4-point Hermite reads.
// Convention: read() BEFORE push(). Delay d = samples since that sample was pushed.
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void prepare (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1; w = 0;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    float maxDelay() const { return (float) (mask - 4); }

    inline void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline float at (int k) const noexcept { return buf[(size_t) ((w - k) & mask)]; }

    inline float readLinear (float d) const noexcept      // d >= 1
    {
        const int i = (int) d; const float f = d - (float) i;
        const float a = at (i), b = at (i + 1);
        return a + f * (b - a);
    }
    inline float readHermite (float d) const noexcept     // d >= 2
    {
        const int i = (int) d; const float f = d - (float) i;
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

//==============================================================================
struct OnePole
{
    float z = 0.0f, a = 1.0f;
    void setCutoff (float hz, float fs) { a = 1.0f - std::exp (-kTwoPi * std::min (hz, fs * 0.45f) / fs); }
    void reset() { z = 0.0f; }
    inline float lp (float x) noexcept { z += a * (x - z); return z; }
};

// Topology-preserving state-variable filter (Simper / Zavalishin)
struct SVF
{
    float k = 1.414f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (float hz, float fs, float q = 0.707f)
    {
        const float g = std::tan (kPi * std::min (hz, fs * 0.49f) / fs);
        k = 1.0f / q; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0.0f; }
    inline void tick (float v0, float& lpOut, float& hpOut) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        lpOut = v2; hpOut = v0 - k * v1 - v2;
    }
    inline float lp (float x) noexcept { float l, h; tick (x, l, h); return l; }
    inline float hp (float x) noexcept { float l, h; tick (x, l, h); return h; }
};

// RBJ cookbook biquad, realised as a topology-preserving state-variable filter (Simper / Zavalishin) with exactly the
// same transfer function. Unlike a direct-form biquad its integrator states stay valid when the coefficients change,
// so a filter that is retuned while audio runs (smoothed tone / EQ controls, mode and speed switches) glides instead of
// clicking. The designs below compute the usual normalised RBJ coefficients; set() converts them.
struct Biquad
{
    float k = 1.414f, a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, mHp = 1.0f, mBp = 0.0f, mLp = 0.0f, ic1 = 0.0f, ic2 = 0.0f;
    // Optional: when a shelf or peak is retuned in steps (every N samples), its output mix (which carries the gain)
    // would step too; with glideSamples = N each set() glides the mix to the new values over N samples instead.
    int glideSamples = 0;
    float tHp = 1.0f, tBp = 0.0f, tLp = 0.0f, dHp = 0.0f, dBp = 0.0f, dLp = 0.0f;
    int glideLeft = 0;
    bool primed = false;
    void reset() { ic1 = ic2 = 0.0f; snapMix(); }
    void snapMix() noexcept { if (glideLeft > 0) { mHp = tHp; mBp = tBp; mLp = tLp; glideLeft = 0; } }
    inline float process (float x) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        const float y = mHp * (x - k * v1 - v2) + mBp * v1 + mLp * v2;
        if (glideLeft > 0)
        {
            if (--glideLeft == 0) { mHp = tHp; mBp = tBp; mLp = tLp; }
            else { mHp += dHp; mBp += dBp; mLp += dLp; }
        }
        return y;
    }
    // H(z) = (nb0 + nb1 z^-1 + nb2 z^-2) / (na0 + na1 z^-1 + na2 z^-2), any stable second-order section
    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        const double b0 = nb0 / na0, b1 = nb1 / na0, b2 = nb2 / na0, c1 = na1 / na0, c2 = na2 / na0;
        const double num = std::max (1.0e-18, 1.0 + c1 + c2), den = std::max (1.0e-18, 1.0 - c1 + c2);
        const double g = std::sqrt (num / den), kk = 2.0 * (1.0 - c2) / (den * g), d0 = 4.0 / den;
        const double B0 = b0 * d0, B1 = b1 * d0, B2 = b2 * d0;
        k = (float) kk;
        tHp = (float) ((B0 - B1 + B2) * 0.25);
        tBp = (float) ((B0 - B2) / (2.0 * g));
        tLp = (float) ((B0 + B1 + B2) / (4.0 * g * g));
        if (glideSamples > 1 && primed)
        {
            const float inv = 1.0f / (float) glideSamples;
            dHp = (tHp - mHp) * inv; dBp = (tBp - mBp) * inv; dLp = (tLp - mLp) * inv;
            glideLeft = glideSamples;
        }
        else { mHp = tHp; mBp = tBp; mLp = tLp; glideLeft = 0; }
        primed = true;
        const double A1 = 1.0 / (1.0 + g * (g + kk));
        a1 = (float) A1; a2 = (float) (g * A1); a3 = (float) (g * g * A1);
    }
    void highpass (double f, double fs, double q)
    {
        const double w = 2.0 * 3.14159265358979 * std::min (f, fs * 0.49) / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void lowpass (double f, double fs, double q)
    {
        const double w = 2.0 * 3.14159265358979 * std::min (f, fs * 0.49) / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak (double f, double fs, double q, double dB)
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * 3.14159265358979 * std::min (f, fs * 0.49) / fs;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void shelf (double f, double fs, double dB, bool high)
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * 3.14159265358979 * std::min (f, fs * 0.49) / fs;
        const double c = std::cos (w), s = std::sin (w), al = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * al;
        if (high)
            set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                 (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        else
            set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                 (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
};

struct EnvFollower
{
    float env = 0.0f, att = 1.0f, rel = 1.0f;
    void prepare (float fs, float attMs, float relMs)
    {
        att = 1.0f - std::exp (-1.0f / (attMs * 0.001f * fs));
        rel = 1.0f - std::exp (-1.0f / (relMs * 0.001f * fs));
    }
    void reset() { env = 0.0f; }
    inline float process (float x) noexcept { env += (x > env ? att : rel) * (x - env); return env; }
};

inline void hadamard8 (float* x) noexcept
{
    for (int h = 1; h < 8; h <<= 1)
        for (int i = 0; i < 8; i += h * 2)
            for (int j = i; j < i + h; ++j)
            {
                const float a = x[j], b = x[j + h];
                x[j] = a + b; x[j + h] = a - b;
            }
    for (int i = 0; i < 8; ++i) x[i] *= 0.35355339f;
}

//==============================================================================
// Stereo tape-style delay: gliding fractional delay time, wow/flutter, HP/LP tone in the loop,
// tanh saturation in the loop (feedback can exceed 100% safely), width -> ping-pong, freeze.
class TapeDelay
{
public:
    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        for (auto& l : line) l.prepare ((int) (fs * 4.1f) + 64);
        maxD = line[0].maxDelay() - 4.0f;
        glideCoef = 1.0f - std::exp (-1.0f / (0.12f * fs));
        frzStep   = 1.0f / (0.06f * fs);
        xfStep    = 1.0f / (0.05f * fs);
        modCoef   = 1.0f - std::exp (-1.0f / (0.03f * fs));   // ~30 ms: MOD knob moves without zipper clicks
        wowInc  = kTwoPi * 0.47f / fs;  flutInc = kTwoPi * 5.9f / fs;
        wowDepth = 0.00030f * fs;       flutDepth = 0.00005f * fs;
        setTone (0.0f);
        reset();
    }

    void reset()
    {
        for (auto& l : line) l.reset();
        for (auto& f : lpf) f.reset();
        for (auto& f : hpf) f.reset();
        curD = targetD; frz = frzTarget; modScale = modTarget; wowPh = flutPh = 0.0f; xf = 1.0f;
    }

    void setTargetSamples (float s, bool snap)
    {
        targetD = std::clamp (s, 4.0f, maxD);
        if (snap) curD = targetD;
    }

    // a stepped change of the delay time (sync on/off, a new note division): instead of gliding there (a wild pitch
    // sweep for big jumps), crossfade from the old read position to the new one over 50 ms
    void jumpToSamples (float s)
    {
        const float t = std::clamp (s, 4.0f, maxD);
        if (std::abs (t - curD) < 1.0f || xf < 1.0f) { targetD = t; return; }
        xfOldD = curD; curD = targetD = t; xf = 0.0f;
    }

    void setTone (float t) // -1 (dark) .. +1 (thin/bright)
    {
        const float lpHz = t < 0.0f ? 16000.0f * std::pow (0.08f, -t) : 16000.0f;
        const float hpHz = t > 0.0f ? 45.0f * std::pow (30.0f, t) : 45.0f;
        for (auto& f : lpf) f.set (lpHz, fs, 0.62f);
        for (auto& f : hpf) f.set (hpHz, fs, 0.62f);
    }

    void setFreeze (bool on) { frzTarget = on ? 1.0f : 0.0f; }
    void setMod (float scale, bool snap) { modTarget = scale; if (snap) modScale = scale; }

    inline void process (float inL, float inR, float fb, float width, float& outL, float& outR) noexcept
    {
        curD += glideCoef * (targetD - curD);
        modScale += modCoef * (modTarget - modScale);
        if (frz < frzTarget) frz = std::min (frzTarget, frz + frzStep);
        else if (frz > frzTarget) frz = std::max (frzTarget, frz - frzStep);

        wowPh += wowInc;   if (wowPh  > kTwoPi) wowPh  -= kTwoPi;
        flutPh += flutInc; if (flutPh > kTwoPi) flutPh -= kTwoPi;
        const float wobble = (1.0f - 0.85f * frz) * modScale;
        const float mL = (wowDepth * std::sin (wowPh)        + flutDepth * std::sin (flutPh))        * wobble;
        const float mR = (wowDepth * std::sin (wowPh + 1.7f) + flutDepth * std::sin (flutPh + 2.3f)) * wobble;

        const float off = wowDepth * 3.0f;
        const float dL = std::clamp (curD + off + mL, 2.0f, maxD);
        const float dR = std::clamp (curD + off + mR, 2.0f, maxD);
        float yL = line[0].readHermite (dL);
        float yR = line[1].readHermite (dR);
        if (xf < 1.0f)
        {
            xf = std::min (1.0f, xf + xfStep);
            const float w = xf * xf * (3.0f - 2.0f * xf);
            const float oL = line[0].readHermite (std::clamp (xfOldD + off + mL, 2.0f, maxD));
            const float oR = line[1].readHermite (std::clamp (xfOldD + off + mR, 2.0f, maxD));
            yL = oL + w * (yL - oL); yR = oR + w * (yR - oR);
        }

        const float fL = hpf[0].hp (lpf[0].lp (yL));
        const float fR = hpf[1].hp (lpf[1].lp (yR));

        const float s  = std::min (1.0f, width * 2.0f);
        const float pp = std::clamp (width * 2.0f - 1.0f, 0.0f, 1.0f);

        const float mid = 0.5f * (inL + inR);
        float xL = mid + s * (inL - mid);
        float xR = mid + s * (inR - mid);
        xL += pp * (mid - xL);
        xR *= (1.0f - pp);

        const float cL = fL + pp * (fR - fL), cR = fR + pp * (fL - fR);
        const float nL = xL + std::tanh (fb * cL);
        const float nR = xR + std::tanh (fb * cR);
        const float rL = yL + pp * (yR - yL), rR = yR + pp * (yL - yR);

        line[0].push (nL + frz * (rL - nL));
        line[1].push (nR + frz * (rR - nR));

        const float oL = fL + frz * (yL - fL), oR = fR + frz * (yR - fR);
        const float om = 0.5f * (oL + oR), os = 0.5f * (oL - oR) * s;
        outL = om + os; outR = om - os;
    }

private:
    DelayLine line[2];
    SVF lpf[2], hpf[2];
    float fs = 48000.0f, maxD = 1000.0f, curD = 1000.0f, targetD = 1000.0f, glideCoef = 0.001f;
    float frz = 0.0f, frzTarget = 0.0f, frzStep = 0.001f, xf = 1.0f, xfStep = 0.001f, xfOldD = 1000.0f;
    float wowPh = 0, flutPh = 0, wowInc = 0, flutInc = 0, wowDepth = 0, flutDepth = 0, modScale = 1.0f, modTarget = 1.0f, modCoef = 0.001f;
};

//==============================================================================
// "Cryo" reverb: pre-delay -> 4-stage 8-channel Hadamard diffuser -> 8-line modulated
// FDN with Householder feedback, per-line damping + low-cut, RT60-calibrated gains, freeze.
class CryoReverb
{
public:
    static constexpr int N = 8, Stages = 4;

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        constexpr float maxScale = 2.05f;
        pre[0].prepare ((int) (0.32f * fs) + 8);
        pre[1].prepare ((int) (0.32f * fs) + 8);

        uint32_t seed = 0x9E3779B9u;
        float range = 0.046f;
        for (int s = 0; s < Stages; ++s)
        {
            for (int i = 0; i < N; ++i)
            {
                const float lo = range * (float) i / N, hi = range * (float) (i + 1) / N;
                diffLen[s][i] = std::max (1.5f, (lo + rnd01 (seed) * (hi - lo)) * fs);
                diff[s][i].prepare ((int) (diffLen[s][i] * maxScale) + 8);
                diffSign[s][i] = rnd01 (seed) < 0.5f ? -1.0f : 1.0f;
                shuffle[s][i] = i;
            }
            for (int i = N - 1; i > 0; --i) std::swap (shuffle[s][i], shuffle[s][(int) (rnd01 (seed) * (float) (i + 1)) % (i + 1)]);
            range *= 0.5f;
        }

        static const float baseMs[N] = { 41.1f, 47.9f, 55.3f, 63.7f, 71.3f, 79.9f, 89.1f, 101.3f };
        static const float rateHz[N] = { 0.17f, 0.23f, 0.31f, 0.37f, 0.47f, 0.59f, 0.71f, 0.89f };
        for (int i = 0; i < N; ++i)
        {
            fdnLen[i]   = baseMs[i] * 0.001f * fs;
            modDepth[i] = (0.10f + 0.035f * (float) i) * 0.001f * fs;
            lfoInc[i]   = kTwoPi * rateHz[i] / fs;
            lfoPh[i]    = kTwoPi * (float) i / N;
            fdn[i].prepare ((int) (fdnLen[i] * maxScale + modDepth[i]) + 16);
            lowcut[i].setCutoff (38.0f, fs);
        }
        scaleCoef = 1.0f - std::exp (-1.0f / (0.25f * fs));
        frzStep   = 1.0f / (0.08f * fs);
        lastRt60 = lastScale = lastDampHz = -1.0f;
        setDamping (9000.0f);
        reset();
    }

    void reset()
    {
        for (auto& p : pre) p.reset();
        for (auto& st : diff) for (auto& d : st) d.reset();
        for (auto& d : fdn) d.reset();
        for (auto& f : damp) f.reset();
        for (auto& f : lowcut) f.reset();
        scale = scaleTarget; preCur = preTarget; frz = frzTarget;
        outGain = outGainTarget; outGainRamp = 0;
    }

    void setSize (float size01, bool snap)
    {
        scaleTarget = 0.30f + 1.70f * size01;
        if (snap) scale = scaleTarget;
    }

    void setPredelayMs (float ms, bool snap)
    {
        preTarget = std::clamp (ms * 0.001f * fs, 1.0f, 0.3f * fs);
        if (snap) preCur = preTarget;
    }

    // Call every few samples with a smoothed RT60. Recomputes only when RT60 or the (gliding) size changed.
    // The output gain then ramps linearly over the next rampSamples samples instead of stepping.
    void setDecay (float rt60, bool snap = false, int rampSamples = 16)
    {
        rt60 = std::max (0.05f, rt60);
        if (same (rt60, lastRt60) && same (scale, lastScale) && ! snap) return;
        lastRt60 = rt60; lastScale = scale;
        for (int i = 0; i < N; ++i)
            gain[i] = std::pow (10.0f, -3.0f * (fdnLen[i] * scale / fs) / rt60);
        outGainTarget = 0.85f / std::sqrt (std::max (1.0f, rt60 * 0.7f));
        if (snap || rampSamples <= 1) { outGain = outGainTarget; outGainRamp = 0; }
        else
        {
            // a shorter decay raises the output gain; the tail built with the long decay is still ringing, so the gain
            // rises over ~0.3 s while that tail dies away instead of making it swell
            const int len = outGainTarget > outGain ? std::max (rampSamples, (int) (0.3f * fs)) : rampSamples;
            outGainStep = (outGainTarget - outGain) / (float) len; outGainRamp = len;
        }
    }

    void setDamping (float hz)
    {
        if (same (hz, lastDampHz)) return;
        lastDampHz = hz;
        for (auto& f : damp) f.setCutoff (hz, fs);
    }
    void setFreeze (bool on) { frzTarget = on ? 1.0f : 0.0f; }

    inline void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        scale  += scaleCoef * (scaleTarget - scale);
        preCur += scaleCoef * (preTarget - preCur);
        if (outGainRamp > 0) { outGain = --outGainRamp == 0 ? outGainTarget : outGain + outGainStep; }
        if (frz < frzTarget) frz = std::min (frzTarget, frz + frzStep);
        else if (frz > frzTarget) frz = std::max (frzTarget, frz - frzStep);
        const float inGain = 1.0f - frz;

        const float pl = pre[0].readLinear (preCur), pr = pre[1].readLinear (preCur);
        pre[0].push (inL * inGain); pre[1].push (inR * inGain);

        float v[N];
        for (int i = 0; i < N; ++i) v[i] = (i & 1) ? pr : pl;

        for (int s = 0; s < Stages; ++s)
        {
            float t[N];
            for (int i = 0; i < N; ++i)
            {
                t[i] = diff[s][i].readLinear (std::max (1.0f, diffLen[s][i] * scale));
                diff[s][i].push (v[i]);
            }
            for (int i = 0; i < N; ++i) v[i] = t[shuffle[s][i]] * diffSign[s][i];
            hadamard8 (v);
        }

        float y[N], f[N], sum = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            lfoPh[i] += lfoInc[i]; if (lfoPh[i] > kTwoPi) lfoPh[i] -= kTwoPi;
            const float d = std::clamp (fdnLen[i] * scale + modDepth[i] * (1.0f + std::sin (lfoPh[i])) + 2.0f,
                                        2.0f, fdn[i].maxDelay());
            y[i] = fdn[i].readHermite (d);
            const float lp = damp[i].lp (y[i]);
            float z = lp + frz * (y[i] - lp);
            z -= lowcut[i].lp (z) * inGain;
            z *= gain[i] + frz * (1.0f - gain[i]);
            f[i] = z; sum += z;
        }
        const float hh = sum * (2.0f / N);
        for (int i = 0; i < N; ++i) fdn[i].push (f[i] - hh + v[i] * inGain);

        const float l = 0.5f * (y[0] + y[2] + y[4] + y[6]);
        const float r = 0.5f * (y[1] + y[3] + y[5] + y[7]);
        const float early = 0.35f;
        outL = (l + early * 0.5f * (v[0] - v[4])) * outGain;
        outR = (r + early * 0.5f * (v[1] - v[5])) * outGain;
    }

private:
    DelayLine pre[2], diff[Stages][N], fdn[N];
    float diffLen[Stages][N] {}, diffSign[Stages][N] {};
    int shuffle[Stages][N] {};
    float fdnLen[N] {}, modDepth[N] {}, lfoInc[N] {}, lfoPh[N] {}, gain[N] {};
    OnePole damp[N], lowcut[N];
    float fs = 48000.0f, scale = 1.0f, scaleTarget = 1.0f, scaleCoef = 0.001f;
    float preCur = 100.0f, preTarget = 100.0f, outGain = 0.5f, outGainTarget = 0.5f, outGainStep = 0.0f;
    int outGainRamp = 0;
    float lastRt60 = -1.0f, lastScale = -1.0f, lastDampHz = -1.0f;
    float frz = 0.0f, frzTarget = 0.0f, frzStep = 0.001f;
};

} // namespace crs
