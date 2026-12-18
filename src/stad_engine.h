// stad_engine.h - Stadiumz: an '80s belt-clip headphone amp for the MPC.
//
// SPDX-License-Identifier: MIT
//
// Modelled on the block diagram and text of the 1986 headphone-amp patent (US 4,627,094, "electronic audio signal
// processor", FIG. 1) and on the owner's manual of the 1984 model. The corners below are the ones the patent prints;
// gains, curves and time constants that it does not print are our reading and are marked "ours". Sources and every
// guess: docs/DESIGN.md.
//
//   in (L+R)/2 -> Input trim -> [ours] noise gate
//      -> high-pass shelf 11: lows down, a 6 dB/oct climb that levels off near 3.5 kHz (Dist lowers the knee: +6 dB mids)
//      -> sustain compressor 12: a FET in the feedback loop. Gain ~30x at idle, held to a fixed output level above
//         that, fast attack, release short in the dirty modes and long in the clean ones. Edge adds 12A: a treble
//         boost that only lives at low level (it fades as the compressor pulls the gain down).
//      -> mode (the four-way switch):
//           DIST   mid band-pass 14 (800 Hz - 5 kHz) -> distortion amp 16 (two LEDs, hard clip) -> complex filter 17
//           EDGE   high-pass 13 (2k/4k shelf) -> distortion amp, driven less -> complex filter 17
//           CLN 1  high-pass 13 -> complex filter 17 (no distortion)
//           CLN 2  low boost 15 (50-400 Hz shelf), no complex filter: the bright, wide clean
//         complex filter 17: lots of lows and mids, a peak near 500 Hz, dips at 250 Hz and 1.6 kHz, 6 dB/oct down
//         from 500 Hz to 4 kHz (undoing shelf 11), then more than 12 dB/oct above 4 kHz (Cab moves that corner, ours)
//      = M, the main program (mono)
//   effects (the three-way switch, plus our Dry):
//      doubler 18: a BBD delay near 20 ms swept by a triangle LFO (~1.7 Hz measured on an X100), then BBD bandwidth
//      chamber echo 19-21: a timed gate on the send, a six-tap BBD (MN3011 tap ratios) and an output delay chip,
//         both fed back to the BBD input. The taps are split between the sides: true stereo, dense and grainy.
//      output mixer 23: right = main + a little doubler; left = doubler + a little main (the 39k / 220k offset mix);
//         the echo goes to both. Chorus off: main on both sides. Width (ours) folds it toward mono.
//   -> Mix (ours, against the dry input) -> Level
//
// The amp is one mono circuit, as on the real box: a stereo input is summed. Bend off forces every bend term to zero
// and the stock path does not read them. No allocation after the constructor, no locks, no host calls.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace stz {

constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 6.28318531f;

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float coefSec(float sec, float fs) { return 1.0f - std::exp(-1.0f / std::max(1e-5f, sec * fs)); }

enum Mode { kDist = 0, kEdge = 1, kCln1 = 2, kCln2 = 3 };
enum Fx { kEchoOff = 0, kNormal = 1, kChorusOff = 2, kDry = 3 };
enum Voice { kLed = 0, kDiode = 1, kFuzz = 2 };

struct Settings
{
    float levelDb = 0;           // output level
    int fx = kNormal;
    int mode = kDist;
    float inputDb = 0;           // drive into the compressor: more input, more squash (the reissue's input slider)
    float sustain = 0.51f;       // 0..1 -> idle gain +12..+46 dB (stock: ~30x, the patent's lower-noise version)
    float treble = 0.5f;         // 12A level-dependent treble boost; 0.5 = stock
    float cab = 0.5f;            // complex filter top corner 2.5..6.5 kHz; 0.5 = 4 kHz (the patent's)
    float gate = 0.2f;           // 0 = off, else threshold -90..-40 dBFS (ours)
    float rateHz = 1.7f;
    float depth = 0.5f;          // 0..1 -> sweep +-0..3.2 ms
    float delayMs = 20.0f;       // doubler centre
    float width = 1.0f;          // 1 = the box's own offset mix, 0 = mono
    float echo = 0.5f;           // chamber echo level, 0.5 = stock
    float time = 1.0f;           // echo clock: 0.5..2 x the stock tap times
    float regen = 0.4f;          // echo recirculation
    float mix = 1.0f;            // against the dry input
    bool bend = false;
    float bClock = 0, bStarve = 0, bPump = 0, bHowl = 0, bFold = 0, bWarble = 0;
    int bVoice = kLed;
};

// ------------------------------------------------------------------------------------------------------------------
// Small parts
// ------------------------------------------------------------------------------------------------------------------
struct Pole   // one-pole low-pass / high-pass
{
    float a = 1, z = 0;
    void set(float fc, float fs) { fc = clampf(fc, 5.0f, 0.45f * fs); a = 1.0f - std::exp(-kTwoPi * fc / fs); }
    float lp(float x) { z += a * (x - z); return z; }
    float hp(float x) { return x - lp(x); }
    void clear() { z = 0; }
};

// First-order shelf (bilinear): H(s) = k * (s + wz) / (s + wp). DC gain k*wz/wp, HF gain k.
struct Shelf1
{
    float b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
    void set(float fz, float fp, float hfGain, float fs)
    {
        const float c = 2.0f * fs;
        const float wz = kTwoPi * clampf(fz, 1.0f, 0.45f * fs), wp = kTwoPi * clampf(fp, 1.0f, 0.45f * fs);
        // prewarp both corners
        const float pz = c * std::tan(wz / c), pp = c * std::tan(wp / c);
        const float n = c + pp;
        b0 = hfGain * (c + pz) / n;
        b1 = hfGain * (pz - c) / n;
        a1 = (pp - c) / n;
    }
    float run(float x) { const float y = b0 * x + b1 * x1 - a1 * y1; x1 = x; y1 = y; return y; }
    void clear() { x1 = y1 = 0; }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float run(float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void clear() { z1 = z2 = 0; }
    void norm(float B0, float B1, float B2, float A0, float A1, float A2)
    {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    void lowpass(float fc, float q, float fs)
    {
        const float w = kTwoPi * clampf(fc, 10.0f, 0.45f * fs) / fs, cw = std::cos(w), al = std::sin(w) / (2.0f * q);
        norm((1 - cw) * 0.5f, 1 - cw, (1 - cw) * 0.5f, 1 + al, -2 * cw, 1 - al);
    }
    void highpass(float fc, float q, float fs)
    {
        const float w = kTwoPi * clampf(fc, 10.0f, 0.45f * fs) / fs, cw = std::cos(w), al = std::sin(w) / (2.0f * q);
        norm((1 + cw) * 0.5f, -(1 + cw), (1 + cw) * 0.5f, 1 + al, -2 * cw, 1 - al);
    }
    void peak(float fc, float q, float db, float fs)
    {
        const float A = std::pow(10.0f, db / 40.0f);
        const float w = kTwoPi * clampf(fc, 10.0f, 0.45f * fs) / fs, cw = std::cos(w), al = std::sin(w) / (2.0f * q);
        norm(1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
    }
};

// 2x oversampler for the clipper: zero-stuffed 31-tap halfband (windowed sinc), the same filter down.
struct Over2
{
    static constexpr int N = 31;
    float h[N] = {};
    float up[N] = {}, dn[N] = {};
    int ui = 0, di = 0;
    Over2()
    {
        const int c = N / 2;
        float sum = 0;
        for (int n = 0; n < N; ++n)
        {
            const float t = (float)(n - c);
            const float s = (n == c) ? 0.5f : std::sin(0.5f * kPi * t) / (kPi * t);
            const float w = 0.42f - 0.5f * std::cos(kTwoPi * n / (N - 1)) + 0.08f * std::cos(2.0f * kTwoPi * n / (N - 1));
            h[n] = s * w;
            sum += h[n];
        }
        for (float& v : h) v /= sum;   // unity DC
    }
    void clear() { std::fill(up, up + N, 0.0f); std::fill(dn, dn + N, 0.0f); ui = di = 0; }
    static float fir(const float* hh, const float* buf, int idx)
    {
        float acc = 0;
        int k = idx;
        for (int n = 0; n < N; ++n) { acc += hh[n] * buf[k]; k = (k == 0) ? N - 1 : k - 1; }
        return acc;
    }
    // push one base-rate sample, get two 2x-rate samples
    void upsample(float x, float& y0, float& y1)
    {
        ui = (ui + 1) % N; up[ui] = 2.0f * x; y0 = fir(h, up, ui);
        ui = (ui + 1) % N; up[ui] = 0.0f;     y1 = fir(h, up, ui);
    }
    float downsample(float a, float b)
    {
        di = (di + 1) % N; dn[di] = a;
        di = (di + 1) % N; dn[di] = b;
        return fir(h, dn, di);
    }
};
constexpr int kOverLatency = 14;   // base-rate samples through Over2 up + down (measured in tests/dsp_test.cpp)

struct Ring
{
    std::vector<float> buf;
    int mask = 0, w = 0;
    void alloc(int minLen)
    {
        int n = 1;
        while (n < minLen) n <<= 1;
        buf.assign((size_t)n, 0.0f);
        mask = n - 1;
        w = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.0f); w = 0; }
    void push(float x) { w = (w + 1) & mask; buf[(size_t)w] = x; }
    float at(int d) const { return buf[(size_t)((w - d) & mask)]; }
    // fractional read, d samples back (d >= 1), cubic Hermite
    float read(float d) const
    {
        d = clampf(d, 1.0f, (float)(mask - 3));
        const int i = (int)d;
        const float f = d - (float)i;
        const float xm1 = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
};

struct Allpass
{
    Ring r;
    int d = 1;
    float g = 0.5f;
    float run(float x)
    {
        const float v = r.at(d);
        const float u = x + g * v;
        r.push(u);
        return v - g * u;
    }
};

// ------------------------------------------------------------------------------------------------------------------
// The engine
// ------------------------------------------------------------------------------------------------------------------
class Engine
{
public:
    static constexpr float kMaxFs = 192000.0f;

    Engine()
    {
        // Everything big is allocated here, once, for the highest rate the MPC could ask for.
        chorus_.alloc((int)(0.12f * kMaxFs));
        bbd_.alloc((int)(0.80f * kMaxFs));
        outChip_.alloc((int)(0.50f * kMaxFs));
        dry_[0].alloc(64);
        dry_[1].alloc(64);
        ap_[0].r.alloc((int)(0.02f * kMaxFs));
        ap_[1].r.alloc((int)(0.02f * kMaxFs));
        prepare(48000.0f);
    }

    void prepare(float fs)
    {
        fs_ = clampf(fs, 8000.0f, kMaxFs);
        ap_[0].d = std::max(1, (int)(0.0047f * fs_)); ap_[0].g = 0.55f;
        ap_[1].d = std::max(1, (int)(0.0073f * fs_)); ap_[1].g = 0.5f;
        rumble_.highpass(40.0f, 0.7f, fs_);
        out10k_.set(10000.0f, fs_);
        hfDetect_.set(2500.0f, fs_);
        dcPost_.set(12.0f, fs_);
        dcLoop_.set(110.0f, fs_);
        chorusTone_.lowpass(7000.0f, 0.6f, fs_);
        lastMode_ = -1;
        lastCab_ = -1.0f;
        lastTime_ = -1.0f;
        reset();
    }

    void reset()
    {
        rumble_.clear(); hp11_.clear(); comp12a_.clear(); bpHp_.clear(); bpLp_.clear(); hp13_.clear(); low15_.clear();
        for (auto& b : cf_) b.clear();
        cfLp1_.clear(); cfTilt_.clear(); out10k_.clear(); hfDetect_.clear(); dcPost_.clear(); dcLoop_.clear();
        chorusTone_.clear(); echoTone_.clear(); echoTone2_.clear();
        over_.clear();
        chorus_.clear(); bbd_.clear(); outChip_.clear(); dry_[0].clear(); dry_[1].clear();
        ap_[0].r.clear(); ap_[1].r.clear();
        env_ = 0; envSlow_ = 0; gateEnv_ = 0; gateGain_ = 0; gateHold_ = 0;
        sendEnv_ = 0; sendFast_ = 0; sendGate_ = 0; sendHold_ = 0;
        lfo_ = 0; lfoDir_ = 1; warbleSh_ = 0; warbleCnt_ = 0; noise_ = 22222u;
        shCnt_ = 0; shHeldC_ = 0; shHeldL_ = 0; shHeldR_ = 0;
        od_ = 0; bbdLast_ = 0;
        fade_ = 1.0f; fadeDir_ = 0;
        primed_ = false;
        sLevel_ = sMix_ = sWidth_ = sEcho_ = sChorus_ = -1.0f;   // snap the smoothers on the next block
    }

    void set(const Settings& s) { want_ = s; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (!(n > 0)) return;
        // A mode change ducks the output for ~6 ms, switches, then comes back (no click from the filters jumping).
        if (want_.mode != cur_.mode && fadeDir_ == 0 && lastMode_ >= 0) fadeDir_ = -1;
        const int keepMode = cur_.mode;
        cur_ = want_;
        if (fadeDir_ == -1) cur_.mode = keepMode;
        if (!cur_.bend)
        {
            cur_.bClock = cur_.bStarve = cur_.bPump = cur_.bHowl = cur_.bFold = cur_.bWarble = 0;
            cur_.bVoice = kLed;
        }
        updateBlock();
        const float fadeStep = 1.0f / (0.006f * fs_);

        for (int i = 0; i < n; ++i)
        {
            const float xl = inL[i], xr = inR[i];
            dry_[0].push(xl);
            dry_[1].push(xr);
            float m = amp(0.5f * (xl + xr));

            // mode-change duck
            if (fadeDir_ != 0)
            {
                fade_ += fadeStep * (float)fadeDir_;
                if (fade_ <= 0.0f)
                {
                    fade_ = 0.0f; fadeDir_ = 1;
                    cur_.mode = want_.mode;
                    updateBlock();
                }
                else if (fade_ >= 1.0f) { fade_ = 1.0f; fadeDir_ = 0; }
            }
            m *= fade_;

            float l = 0, r = 0;
            effects(m, l, r);

            // smoothers
            sLevel_ += kSm_ * (level_ - sLevel_);
            sMix_ += kSm_ * (cur_.mix - sMix_);
            const float dl = dry_[0].at(kOverLatency), dr = dry_[1].at(kOverLatency);
            const float wet = sMix_ * trim_, dryG = 1.0f - sMix_;
            float ol = (l * wet + dl * dryG) * sLevel_;
            float orr = (r * wet + dr * dryG) * sLevel_;
            // safety: never past full scale, never NaN out to the MPC
            if (!(std::fabs(ol) < 8.0f)) ol = 0.0f;
            if (!(std::fabs(orr) < 8.0f)) orr = 0.0f;
            outL[i] = softLimit(ol);
            outR[i] = softLimit(orr);
        }
    }

    float sampleRate() const { return fs_; }

private:
    // ---- per-block coefficient work --------------------------------------------------------------------------------
    void updateBlock()
    {
        const Settings& s = cur_;
        const bool dist = s.mode == kDist;
        // 11: shelf high-pass. Lows ~15 dB down, a 6 dB/oct climb from 600 Hz to the knee. Dist lowers the knee so the
        //     mids come up ~6 dB (the patent's SW100). The knee values are ours; the patent gives "about 5 kHz".
        if (s.mode != lastMode_)
        {
            if (dist) hp11_.set(600.0f, 2300.0f, 1.0f, fs_);
            else hp11_.set(600.0f, 4600.0f, 1.0f, fs_);
            bpHp_.set(800.0f, fs_);                      // 14: mid band 800 Hz .. 5 kHz
            bpLp_.set(5000.0f, fs_);
            hp13_.set(2000.0f, 4000.0f, 1.0f, fs_);      // 13: the 2k / 4k hi-pass shelf (+6 dB above 4 kHz)
            low15_.set(300.0f, 120.0f, 1.0f, fs_);       // 15: low boost, +8 dB below ~120 Hz, gone by 400 Hz (ours)
            lastMode_ = s.mode;
        }
        if (std::fabs(s.cab - lastCab_) > 1e-4f)
        {
            // 17: the complex filter. Peak ~500 Hz, dips at 250 Hz and 1.6 kHz, >12 dB/oct above the corner.
            const float fc = 2500.0f * std::pow(6500.0f / 2500.0f, clampf(s.cab, 0.0f, 1.0f));
            cf_[0].highpass(75.0f, 0.6f, fs_);
            cf_[1].peak(250.0f, 1.4f, -5.0f, fs_);
            cf_[2].peak(520.0f, 0.9f, 2.0f, fs_);
            cfTilt_.set(4000.0f, 500.0f, 0.125f, fs_);   // the 6 dB/oct fall from 500 Hz to 4 kHz: undoes shelf 11
            cf_[3].peak(1600.0f, 1.6f, -7.0f, fs_);
            cf_[4].lowpass(fc, 0.75f, fs_);
            cfLp1_.set(fc * 1.25f, fs_);
            lastCab_ = s.cab;
        }
        const float tm = clampf(s.time * (1.0f + 1.5f * s.bClock), 0.25f, 4.0f);
        if (std::fabs(tm - lastTime_) > 1e-4f)
        {
            // MN3011 bandwidth falls with the clock: longer delays are darker.
            const float fc = 4200.0f / std::pow(tm, 0.8f);
            echoTone_.lowpass(fc, 0.6f, fs_);
            echoTone2_.set(fc * 1.3f, fs_);
            lastTime_ = tm;
        }

        // compressor 12 (FET in the feedback loop): gain ~30x at idle, a fixed output level above that.
        gmax_ = dbToGain(12.0f + 34.0f * clampf(s.sustain, 0.0f, 1.0f));
        if (s.mode == kEdge) gmax_ *= 0.30f;            // Edge: the op amp's gain is cut (patent, second mode)
        target_ = (s.mode == kEdge) ? 0.16f : (s.mode == kCln2 ? 0.45f : 0.25f);
        const bool clean = s.mode == kCln1 || s.mode == kCln2;
        const float pump = s.bPump;
        attack_ = coefSec((clean ? 0.00005f : 0.0003f) * (1.0f + 12.0f * pump), fs_);   // the FET loop is near-instant
        release_ = coefSec((clean ? 0.09f : 0.045f) * (1.0f + 6.0f * pump), fs_);   // C106 ~50 ms (patent); clean a little slower
        releaseSlow_ = coefSec(clean ? 0.5f : 0.25f, fs_);
        // 12A: the treble boost that only lives at low level. Stock in Edge; the knob adds it to the others above noon.
        const float t = clampf(s.treble, 0.0f, 1.0f);
        tb_ = (s.mode == kEdge) ? 3.0f * t : std::max(0.0f, t - 0.5f) * 4.0f;
        comp12a_.set(2200.0f, fs_);

        // distortion amp 16
        const float st = s.bStarve;
        clipLevel_ = 1.0f - 0.65f * st;
        clipBias_ = 0.45f * st + (s.bVoice == kFuzz ? 0.25f : 0.0f);
        distGain_ = (s.mode == kDist) ? 14.0f : 24.0f;
        if (s.bVoice == kDiode) distGain_ *= 0.8f;
        // per-mode makeup, so every mode sits near the input's loudness at the default settings (tests/level)
        static const float kTrimDb[4] = { 2.7f, 2.4f, 27.6f, 7.0f };
        level_ = dbToGain(s.levelDb);
        trim_ = dbToGain(kTrimDb[clampModeIdx(s.mode)]);

        // gate (ours)
        gateOn_ = s.gate > 0.005f;
        gateThr_ = dbToGain(-90.0f + 50.0f * clampf(s.gate, 0.0f, 1.0f));

        // doubler 18
        const float rate = clampf(s.rateHz, 0.05f, 12.0f) * (1.0f + 6.0f * s.bWarble);
        lfoInc_ = 4.0f * rate / fs_;                 // triangle -1..1..-1 once per period
        sweep_ = 0.0032f * clampf(s.depth, 0.0f, 1.0f) * fs_;
        centre_ = clampf(s.delayMs, 3.0f, 40.0f) * 0.001f * fs_ * (1.0f + 1.2f * s.bClock);
        // chamber echo 19-21: MN3011 tap stage counts, the longest tap 90 ms at Time 1 (ours: the clock is not printed)
        static const float kStages[6] = { 396.0f, 662.0f, 1194.0f, 1726.0f, 2790.0f, 3328.0f };
        for (int k = 0; k < 6; ++k) tap_[k] = 0.090f * tm * fs_ * kStages[k] / 3328.0f;
        chip_ = 0.055f * tm * fs_;
        const float rg = clampf(s.regen, 0.0f, 1.0f);
        fbA_ = 0.32f * rg + 0.45f * s.bHowl;
        fbB_ = 0.30f * rg + 0.40f * s.bHowl;
        echoLevel_ = 0.75f * clampf(s.echo, 0.0f, 1.0f);
        shN_ = 1 + (int)(7.0f * s.bClock);           // sample-and-hold: the bent clock's grit

        kSm_ = coefSec(0.02f, fs_);
        if (sLevel_ < 0) { sLevel_ = level_; sMix_ = s.mix; sWidth_ = s.width; sEcho_ = echoLevel_; }
    }

    static int clampModeIdx(int m) { return m < 0 ? 0 : (m > 3 ? 3 : m); }

    static float softLimit(float x)
    {
        // the line driver: transparent below 0.6, a soft shoulder above, never past 0.93. Pick attacks reach it.
        const float a = std::fabs(x);
        if (a <= 0.6f) return x;
        const float y = 0.6f + 0.33f * std::tanh((a - 0.6f) / 0.33f);
        return x < 0 ? -y : y;
    }

    float clip(float x) const
    {
        // two LEDs to ground on the op amp output: a hard knee (Voice LED); the original four-diode soft clip (Diode);
        // a lopsided germanium-ish clip (Fuzz). Fold (bend) wraps the peaks back.
        x += clipBias_;
        const float L = clipLevel_;
        float y;
        switch (cur_.bVoice)
        {
            case kDiode: { const float u = x / L; y = L * u / std::pow(1.0f + std::pow(std::fabs(u), 1.6f), 1.0f / 1.6f); break; }
            case kFuzz:
            {
                const float u = x / L;
                y = u > 0 ? L * u / std::sqrt(std::sqrt(1.0f + u * u * u * u)) : L * u / (1.0f + std::fabs(u) * 0.7f);
                break;
            }
            default:
            {
                const float u = x / L, u2 = u * u;
                y = L * u / std::sqrt(std::sqrt(1.0f + u2 * u2));
                break;
            }
        }
        if (cur_.bFold > 0.0f)
        {
            const float f = std::sin(x * (1.0f + 4.0f * cur_.bFold) * 1.3f) * L;
            y += cur_.bFold * (f - y);
        }
        return y;
    }

    // ---- the amp: one mono sample in, the main program out --------------------------------------------------------
    float amp(float x)
    {
        const Settings& s = cur_;
        x *= dbToGainFast(s.inputDb);
        x = rumble_.run(x);

        if (gateOn_)
        {
            const float a = std::fabs(x);
            gateEnv_ += (a > gateEnv_ ? 0.2f : 0.0015f) * (a - gateEnv_);
            if (gateEnv_ > gateThr_) gateHold_ = (int)(0.06f * fs_);
            else if (gateHold_ > 0) --gateHold_;
            const float tgt = gateHold_ > 0 ? 1.0f : 0.0f;
            gateGain_ += (tgt > gateGain_ ? 0.02f : 0.0008f) * (tgt - gateGain_);
            x *= gateGain_;
        }

        x = hp11_.run(x);

        // 12: detector on the shelf's output, peak style
        const float a = std::fabs(x);
        if (a > env_) env_ += attack_ * (a - env_);
        else env_ += release_ * (a - env_);
        if (a > envSlow_) envSlow_ += attack_ * 0.25f * (a - envSlow_);
        else envSlow_ += releaseSlow_ * (a - envSlow_);
        const float e = std::max(env_, 0.35f * envSlow_);      // a hard note holds the gain down a little longer
        const float g = gmax_ / (1.0f + gmax_ * e / target_);
        float y = x;
        if (tb_ > 0.0f)
        {
            // 12A: C1/C2 give the high end more gain only while the FET is open (low level)
            const float hf = comp12a_.hp(x);
            y += tb_ * (g / gmax_) * hf;
        }
        else comp12a_.lp(x);
        y *= g;
        // the compressor's op amp: a pick attack that beats the FET clips the op amp itself ("acceptable", says the
        // patent). A soft rail at ~2.4x the held level.
        if (s.mode != kCln2) y = rail(y);

        switch (s.mode)
        {
            case kDist: y = bpLp_.lp(bpHp_.hp(y)); y = distort(y * distGain_); y = complexFilter(y); break;
            case kEdge: y = hp13_.run(y); y = distort(y * distGain_); y = complexFilter(y); break;
            case kCln1: y = hp13_.run(y); y = distort(y, true); y = complexFilter(y); break;
            default:    y = rail(low15_.run(y)); y = distort(y, true); break;   // 15 is its own op-amp stage
        }
        y = out10k_.lp(y);
        // the bent rails' DC goes; the stock path has none to speak of
        y = dcPost_.hp(y);
        return y;
    }

    static float rail(float x)
    {
        constexpr float R = 0.6f;
        const float u = x / R;
        return R * u / std::sqrt(1.0f + u * u);
    }

    float distort(float x, bool linear = false)
    {
        // 2x around the clipper. The clean modes run the same filters (same latency in every mode) with no clip.
        float a, b;
        over_.upsample(x, a, b);
        if (!linear) { a = clip(a); b = clip(b); }
        return over_.downsample(a, b);
    }

    float complexFilter(float x)
    {
        for (auto& b : cf_) x = b.run(x);
        x = cfTilt_.run(x);
        return cfLp1_.lp(x);
    }

    // ---- effects: the doubler and the chamber echo, and the output mixer ------------------------------------------
    void effects(float m, float& l, float& r)
    {
        const Settings& s = cur_;
        const int fx = s.fx;
        const bool chorusOn = fx == kNormal || fx == kEchoOff;
        const bool echoOn = fx == kNormal || fx == kChorusOff;

        // doubler (always runs, so switching it in is seamless)
        chorus_.push(m);
        lfo_ += lfoInc_ * (float)lfoDir_;
        if (lfo_ > 1.0f) { lfo_ = 2.0f - lfo_; lfoDir_ = -1; }
        if (lfo_ < -1.0f) { lfo_ = -2.0f - lfo_; lfoDir_ = 1; }
        float mod = lfo_;
        if (s.bWarble > 0.0f)
        {
            if (--warbleCnt_ <= 0)
            {
                warbleCnt_ = (int)(0.07f * fs_);
                noise_ = noise_ * 1664525u + 1013904223u;
                warbleSh_ = ((float)(noise_ >> 8) / 8388608.0f) - 1.0f;
            }
            mod += s.bWarble * 1.5f * warbleSh_;
        }
        float d = chorusTone_.run(chorus_.read(centre_ + sweep_ * mod));

        // chamber echo: the timed turn-on gate opens on a pick attack and holds (ours: the patent names it only)
        const float am = std::fabs(m);
        sendFast_ += 0.05f * (am - sendFast_);
        sendEnv_ += 0.0005f * (am - sendEnv_);
        if (sendFast_ > 1.8f * sendEnv_ + 0.002f) sendHold_ = (int)(3.0f * fs_);
        else if (sendHold_ > 0) --sendHold_;
        const float gt = sendHold_ > 0 ? 1.0f : 0.0f;
        sendGate_ += (gt > sendGate_ ? 0.004f : 0.00004f) * (gt - sendGate_);

        float in = ap_[1].run(ap_[0].run(m * sendGate_));
        float fb = fbA_ * bbdLast_ + fbB_ * od_;
        fb = dcLoop_.hp(fb);
        if (s.bHowl > 0.0f) fb = std::tanh(fb);
        bbd_.push(echoTone2_.lp(echoTone_.run(in + fb)));
        float t[6];
        for (int k = 0; k < 6; ++k) t[k] = bbd_.read(tap_[k]);
        bbdLast_ = t[5];
        outChip_.push(t[5]);
        od_ = outChip_.read(chip_);
        float revL = 0.62f * t[0] + 0.50f * t[2] - 0.42f * t[4] + 0.40f * od_;
        float revR = 0.58f * t[1] - 0.48f * t[3] + 0.44f * t[5] - 0.40f * od_;

        // bent clock: the wet goes through a sample-and-hold (aliasing grit)
        if (shN_ > 1)
        {
            if (++shCnt_ >= shN_) { shCnt_ = 0; shHeldC_ = d; shHeldL_ = revL; shHeldR_ = revR; }
            d = shHeldC_; revL = shHeldL_; revR = shHeldR_;
        }

        sChorus_ += kSm_ * ((chorusOn ? 1.0f : 0.0f) - sChorus_);
        sEcho_ += kSm_ * ((echoOn ? echoLevel_ : 0.0f) - sEcho_);
        sWidth_ += kSm_ * (s.width - sWidth_);
        const float c = sChorus_;
        // output mixer 23: right = main + dub (doubler through 220k), left = doubler + main through 220k.
        // Chorus off: main on both. Dry: main on both, no echo.
        constexpr float kOff = 39.0f / 220.0f;
        float L = c * (d + kOff * m) + (1.0f - c) * m;
        float R = m + c * kOff * d;
        L += sEcho_ * revL;
        R += sEcho_ * revR;
        const float w = clampf(sWidth_, 0.0f, 1.0f);
        const float mid = 0.5f * (L + R), side = 0.5f * (L - R) * w;
        l = mid + side;
        r = mid - side;
    }

    static float dbToGainFast(float db) { return std::exp(db * 0.115129255f); }

    Settings want_, cur_;
    float fs_ = 48000.0f;
    int lastMode_ = -1;
    float lastCab_ = -1.0f, lastTime_ = -1.0f;

    Biquad rumble_;
    Shelf1 hp11_, hp13_, low15_, cfTilt_;
    Pole comp12a_, bpHp_, bpLp_, cfLp1_, out10k_, hfDetect_, dcPost_, dcLoop_, echoTone2_;
    Biquad cf_[5];
    Biquad chorusTone_, echoTone_;
    Over2 over_;
    Ring chorus_, bbd_, outChip_, dry_[2];
    Allpass ap_[2];

    float gmax_ = 30, target_ = 0.25f, attack_ = 0.01f, release_ = 0.001f, releaseSlow_ = 0.0001f, tb_ = 0;
    float env_ = 0, envSlow_ = 0;
    bool gateOn_ = false;
    float gateThr_ = 1e-4f, gateEnv_ = 0, gateGain_ = 0;
    int gateHold_ = 0;
    float clipLevel_ = 1, clipBias_ = 0, distGain_ = 14, level_ = 1, trim_ = 1;

    float lfo_ = 0, lfoInc_ = 0, sweep_ = 0, centre_ = 960;
    int lfoDir_ = 1;
    float warbleSh_ = 0;
    int warbleCnt_ = 0;
    uint32_t noise_ = 22222u;
    float sendEnv_ = 0, sendFast_ = 0, sendGate_ = 0;
    int sendHold_ = 0;
    float tap_[6] = {}, chip_ = 2640, fbA_ = 0.13f, fbB_ = 0.12f, echoLevel_ = 0.375f, od_ = 0, bbdLast_ = 0;
    int shN_ = 1, shCnt_ = 0;
    float shHeldC_ = 0, shHeldL_ = 0, shHeldR_ = 0;

    float fade_ = 1.0f;
    int fadeDir_ = 0;
    bool primed_ = false;
    float kSm_ = 0.001f, sLevel_ = -1, sMix_ = -1, sWidth_ = -1, sEcho_ = -1, sChorus_ = -1;
};

}  // namespace stz
