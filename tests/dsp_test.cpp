// dsp_test.cpp - Stadiumz engine tests: stability, latency, levels per mode, every program, bends, long feedback runs.
//
// SPDX-License-Identifier: MIT
// Built and run by tools/run_tests.py (zig c++, -Wall -Wextra -Wshadow -Werror). Exit code 0 = pass.
// `dsp_test levels` prints the per-mode loudness table used to set kTrimDb, and writes build/demo_*.wav renders.

#include "stad_engine.h"
#include "stad_map.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace stz;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); ++g_fail; } } while (0)

static const float kFs = 48000.0f;

// A plucked "guitar": Karplus-Strong strings, a riff of notes and a chord, peaks near -6 dBFS.
static std::vector<float> guitar(float seconds, float gain = 1.0f, unsigned seed = 7)
{
    const int n = (int)(seconds * kFs);
    std::vector<float> out((size_t)n, 0.0f);
    const float notes[] = { 82.4f, 110.0f, 146.8f, 196.0f, 246.9f, 329.6f, 220.0f, 164.8f };
    unsigned s = seed;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return ((float)(s >> 8) / 8388608.0f) - 1.0f; };
    const float step = 0.5f;
    for (int k = 0; k * step < seconds - 0.2f; ++k)
    {
        const bool chord = (k % 8) == 7;
        const int voices = chord ? 3 : 1;
        for (int vI = 0; vI < voices; ++vI)
        {
            const float f = notes[(k + vI * 2) % 8];
            const int len = std::max(2, (int)(kFs / f));
            std::vector<float> line((size_t)len);
            for (auto& x : line) x = rnd();
            const int start = (int)(k * step * kFs) + vI * 240;
            float prev = 0;
            for (int i = 0; start + i < n && i < (int)(1.6f * kFs); ++i)
            {
                const size_t j = (size_t)(i % len);
                const float y = line[j];
                line[j] = 0.996f * 0.5f * (y + prev);
                prev = y;
                out[(size_t)(start + i)] += 0.33f * gain * y / (float)voices * (chord ? 1.6f : 1.0f);
            }
        }
    }
    return out;
}


// level_check's signals (handbook tools/level_check.cpp): saw plucks every 0.5 s, and a saw-chord pad
static std::vector<float> sawSignal(float seconds, bool pad)
{
    const int n = (int)(seconds * kFs);
    std::vector<float> x((size_t)n);
    const float notes[4] = { 110.0f, 146.83f, 164.81f, 98.0f };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / (double)kFs;
        if (pad) { double sum = 0; for (double f : { 220.0, 277.18, 329.63 }) { double ph = std::fmod(t * f, 1.0); sum += 2 * ph - 1; } x[(size_t)i] = (float)(0.18 * sum); }
        else { const int k = (int)(t / 0.5); const double tt = t - k * 0.5; const double ph = std::fmod(tt * notes[k % 4], 1.0);
               x[(size_t)i] = (float)(0.5 * (2 * ph - 1) * std::exp(-tt / 0.12)); }
    }
    return x;
}

// BS.1770 K-weighting at 48 kHz, ungated loudness of a stereo pair after the first second
static double kLoud(const std::vector<float>& l, const std::vector<float>& r)
{
    auto kw = [](const std::vector<float>& x) {
        Biquad a, b;
        a.b0 = 1.53512485958697f; a.b1 = -2.69169618940638f; a.b2 = 1.19839281085285f; a.a1 = -1.69065929318241f; a.a2 = 0.73248077421585f;
        b.b0 = 1.0f; b.b1 = -2.0f; b.b2 = 1.0f; b.a1 = -1.99004745483398f; b.a2 = 0.99007225036621f;
        double acc = 0; size_t c = 0;
        for (size_t i = 0; i < x.size(); ++i) { const float y = b.run(a.run(x[i])); if (i >= (size_t)kFs) { acc += (double)y * y; ++c; } }
        return acc / (double)std::max<size_t>(1, c);
    };
    return -0.691 + 10.0 * std::log10(kw(l) + kw(r) + 1e-20);
}

struct Render { std::vector<float> l, r; };

static Render run(const Settings& s, const std::vector<float>& in, int block = 128, float fs = kFs)
{
    auto e = std::make_unique<Engine>();
    e->prepare(fs);
    e->set(s);
    Render o;
    o.l.assign(in.size(), 0.0f);
    o.r.assign(in.size(), 0.0f);
    for (size_t i = 0; i < in.size(); i += (size_t)block)
    {
        const int n = (int)std::min((size_t)block, in.size() - i);
        e->set(s);
        e->process(in.data() + i, in.data() + i, o.l.data() + i, o.r.data() + i, n);
    }
    return o;
}

static double rmsDb(const std::vector<float>& x, size_t from = 0)
{
    double acc = 0;
    size_t c = 0;
    for (size_t i = from; i < x.size(); ++i) { acc += (double)x[i] * x[i]; ++c; }
    return 10.0 * std::log10(acc / (double)std::max<size_t>(1, c) + 1e-20);
}

static float peak(const std::vector<float>& x)
{
    float p = 0;
    for (float v : x) p = std::max(p, std::fabs(v));
    return p;
}

static bool finite(const std::vector<float>& x)
{
    for (float v : x) if (!std::isfinite(v)) return false;
    return true;
}

static Settings defaults()
{
    float v[kNumParams];
    for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i];
    return toSettings(v);
}

static Settings program(const ProgDef& pd)
{
    float v[kNumParams];
    for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i];
    for (const KV& x : pd.kv) v[x.p] = x.v;
    return toSettings(v);
}

static void writeWav(const std::string& path, const Render& r)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t n = (uint32_t)r.l.size(), rate = (uint32_t)kFs, bytes = n * 4;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32(rate); u32(rate * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        const int16_t a = (int16_t)std::lround(std::clamp(r.l[i], -1.0f, 1.0f) * 32767.0f);
        const int16_t b = (int16_t)std::lround(std::clamp(r.r[i], -1.0f, 1.0f) * 32767.0f);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}

static void testLatency()
{
    Over2 o;
    int found = -1;
    for (int i = 0; i < 64; ++i)
    {
        float a, b;
        o.upsample(i == 0 ? 1.0f : 0.0f, a, b);
        const float y = o.downsample(a, b);
        if (y > 0.4f) { found = i; break; }
    }
    CHECK(found == kOverLatency, "oversampler latency %d, kOverLatency %d", found, kOverLatency);
}

static void testSilence()
{
    std::vector<float> z((size_t)(2 * kFs), 0.0f);
    Render r = run(defaults(), z);
    CHECK(finite(r.l) && finite(r.r), "silence: not finite");
    CHECK(peak(r.l) < 1e-4f && peak(r.r) < 1e-4f, "silence in, %.6f / %.6f out", peak(r.l), peak(r.r));
}

static void testPrograms(bool print)
{
    const std::vector<float> pl = sawSignal(8.0f, false), pd = sawSignal(8.0f, true);
    const double inP = kLoud(pl, pl), inD = kLoud(pd, pd);
    for (const ProgDef& pg : programs())
    {
        Settings s = program(pg);
        Render a = run(s, pl), b = run(s, pd);
        CHECK(finite(a.l) && finite(a.r) && finite(b.l), "program %s: not finite", pg.name);
        const float pk = std::max(std::max(peak(a.l), peak(a.r)), std::max(peak(b.l), peak(b.r)));
        const double db = 0.5 * (kLoud(a.l, a.r) - inP + kLoud(b.l, b.r) - inD);
        CHECK(pk < 0.95f, "program %s: peak %.3f", pg.name, pk);
        CHECK(db > -5.0 && db < 4.0, "program %s: %+.1f dB against the input", pg.name, db);
        if (print) std::printf("  %-24s %+6.1f dB  peak %.2f\n", pg.name, db, pk);
    }
}

static void testModes(bool print)
{
    // each mode at the defaults against level_check's pluck and pad (the house gate: -2 .. +2.5 dB)
    const std::vector<float> pl = sawSignal(8.0f, false), pd = sawSignal(8.0f, true);
    const double inP = kLoud(pl, pl), inD = kLoud(pd, pd);
    const char* names[4] = { "Dist", "Edge", "Cln 1", "Cln 2" };
    for (int m = 0; m < 4; ++m)
    {
        for (int fx : { kDry, kNormal })
        {
            Settings s = defaults();
            s.mode = m;
            s.fx = fx;
            Render a = run(s, pl), b = run(s, pd);
            const double dp = kLoud(a.l, a.r) - inP, dd = kLoud(b.l, b.r) - inD;
            const float pk = std::max(peak(a.l), peak(b.l));
            if (print) std::printf("  mode %-6s %-6s pluck %+6.1f dB, pad %+6.1f dB, mean %+5.1f, peak %.2f\n", names[m],
                                   fx == kDry ? "dry" : "normal", dp, dd, 0.5 * (dp + dd), pk);
            CHECK(0.5 * (dp + dd) > -2.0 && 0.5 * (dp + dd) < 2.5, "mode %s level %+.1f dB against the input", names[m], 0.5 * (dp + dd));
            CHECK(pk < 0.95f, "mode %s peak %.2f", names[m], pk);
            if (print && fx == kNormal) writeWav(std::string("build/demo_") + std::to_string(m) + ".wav", run(s, guitar(10.0f)));
        }
    }
}

static void testEdgeCleansUp()
{
    // Edge: the guitar's volume rolled back should be much cleaner than full up. Measure crest of the 1st harmonic
    // crudely: compare high-band energy ratio of quiet vs full.
    Settings s = defaults();
    s.mode = kEdge;
    s.fx = kDry;
    std::vector<float> sine((size_t)kFs), soft((size_t)kFs);
    for (size_t i = 0; i < sine.size(); ++i) { sine[i] = 0.5f * std::sin(kTwoPi * 220.0f * (float)i / kFs); soft[i] = 0.05f * sine[i] / 0.5f; }
    auto thd = [&](const std::vector<float>& x) {
        Render r = run(s, x);
        // least-squares fit of the 220 Hz fundamental over whole cycles; the rest is distortion
        const size_t i0 = (size_t)(0.5f * kFs), n = (size_t)(220 * 0.5f * kFs / 220.0f);
        double c = 0, sn = 0, tot = 0;
        for (size_t i = i0; i < i0 + n; ++i)
        {
            const double ph = 2.0 * 3.14159265358979 * 220.0 * (double)i / kFs;
            c += r.l[i] * std::cos(ph); sn += r.l[i] * std::sin(ph);
        }
        c *= 2.0 / (double)n; sn *= 2.0 / (double)n;
        double res = 0;
        for (size_t i = i0; i < i0 + n; ++i)
        {
            const double ph = 2.0 * 3.14159265358979 * 220.0 * (double)i / kFs;
            const double e = r.l[i] - c * std::cos(ph) - sn * std::sin(ph);
            res += e * e; tot += (double)r.l[i] * r.l[i];
        }
        return res / std::max(1e-12, tot);
    };
    const double hot = thd(sine), cool = thd(soft);
    std::printf("  edge: distortion fraction hot %.5f, rolled back %.5f\n", hot, cool);
    CHECK(cool < hot * 0.6, "edge does not clean up with the guitar volume (%.3f vs %.3f)", cool, hot);
}

static void testLongFeedback()
{
    // 60 s steady chord with Regen and Howl at full: bounded, no DC build-up
    Settings s = defaults();
    s.regen = 1.0f; s.echo = 1.0f; s.time = 2.0f; s.bend = true; s.bHowl = 1.0f; s.bClock = 1.0f;
    std::vector<float> in((size_t)(60 * kFs));
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = 0.2f * (std::sin(kTwoPi * 110.0f * (float)i / kFs) + std::sin(kTwoPi * 164.8f * (float)i / kFs));
    Render r = run(s, in, 256);
    CHECK(finite(r.l) && finite(r.r), "long feedback: not finite");
    CHECK(peak(r.l) <= 1.0f && peak(r.r) <= 1.0f, "long feedback: peak %.3f", peak(r.l));
    double dcL = 0;
    for (size_t i = r.l.size() - (size_t)kFs; i < r.l.size(); ++i) dcL += r.l[i];
    dcL /= kFs;
    CHECK(std::fabs(dcL) < 0.02, "long feedback: DC %.4f", dcL);
    // and stock regen at max decays after the input stops
    Settings t = defaults();
    t.regen = 1.0f; t.echo = 1.0f;
    std::vector<float> burst = guitar(2.0f);
    burst.resize((size_t)(14 * kFs), 0.0f);
    Render u = run(t, burst);
    std::vector<float> tail(u.l.end() - (std::ptrdiff_t)kFs, u.l.end());
    CHECK(rmsDb(tail) < -60.0, "stock regen at max does not die away (%.1f dB in the last second)", rmsDb(tail));
}

static void testBlocksAndRates()
{
    std::vector<float> g = guitar(3.0f);
    Render a = run(defaults(), g, 128), b = run(defaults(), g, 37);
    double diff = 0;
    for (size_t i = 0; i < a.l.size(); ++i) diff = std::max(diff, (double)std::fabs(a.l[i] - b.l[i]));
    CHECK(diff < 0.05, "block size changes the sound: %.4f", diff);
    for (float fs : { 44100.0f, 96000.0f })
    {
        Render r = run(defaults(), g, 512, fs);
        CHECK(finite(r.l) && peak(r.l) <= 1.0f, "rate %.0f: bad output", fs);
    }
}

static void testBends()
{
    std::vector<float> g = guitar(4.0f);
    Settings off = defaults();
    Render a = run(off, g);
    Settings inert = defaults();
    inert.bClock = inert.bStarve = inert.bPump = inert.bHowl = inert.bFold = inert.bWarble = 1.0f;
    inert.bVoice = kFuzz;   // bend off: every bend ignored
    Render b = run(inert, g);
    double diff = 0;
    for (size_t i = 0; i < a.l.size(); ++i) diff = std::max(diff, (double)std::fabs(a.l[i] - b.l[i]));
    CHECK(diff == 0.0, "bend off is not bit-identical (%.6f)", diff);
    const char* names[] = { "Clock", "Starve", "Pump", "Howl", "Fold", "Warble" };
    for (int k = 0; k < 6; ++k)
    {
        Settings s = defaults();
        s.bend = true;
        float* f[] = { &s.bClock, &s.bStarve, &s.bPump, &s.bHowl, &s.bFold, &s.bWarble };
        *f[k] = 0.8f;
        Render r = run(s, g);
        double d = 0;
        for (size_t i = 0; i < a.l.size(); ++i) d += std::fabs(a.l[i] - r.l[i]);
        d /= (double)a.l.size();
        CHECK(finite(r.l) && peak(r.l) <= 1.0f, "bend %s: bad output", names[k]);
        CHECK(d > 1e-3, "bend %s does nothing (%.5f)", names[k], d);
    }
}


static void testKnobsLive()
{
    // every control on the AMP page changes the sound (no dead knobs)
    std::vector<float> g = guitar(4.0f), q = guitar(4.0f, 0.03f);
    struct K { const char* name; void (*f)(Settings&); bool quiet; int mode; };
    const K ks[] = {
        { "Input", [](Settings& s) { s.inputDb = 12; }, false, kCln1 },
        { "Sustain", [](Settings& s) { s.sustain = 1.0f; }, false, kDist },
        { "Treble", [](Settings& s) { s.treble = 1.0f; }, false, kEdge },
        { "Treble (Dist)", [](Settings& s) { s.treble = 1.0f; }, false, kDist },
        { "Cab", [](Settings& s) { s.cab = 1.0f; }, false, kDist },
        { "Gate", [](Settings& s) { s.gate = 1.0f; }, true, kDist },
        { "Rate", [](Settings& s) { s.rateHz = 5.0f; }, false, kCln2 },
        { "Depth", [](Settings& s) { s.depth = 1.0f; }, false, kCln2 },
        { "Delay", [](Settings& s) { s.delayMs = 8.0f; }, false, kCln2 },
        { "Width", [](Settings& s) { s.width = 0.0f; }, false, kCln2 },
        { "Echo", [](Settings& s) { s.echo = 1.0f; }, false, kCln2 },
        { "Time", [](Settings& s) { s.time = 2.0f; }, false, kCln2 },
        { "Regen", [](Settings& s) { s.regen = 1.0f; }, false, kCln2 },
        { "Mix", [](Settings& s) { s.mix = 0.3f; }, false, kDist },
        { "Level", [](Settings& s) { s.levelDb = -6.0f; }, false, kDist },
    };
    for (const K& k : ks)
    {
        Settings a = defaults(), b = defaults();
        a.mode = b.mode = k.mode;
        k.f(b);
        const std::vector<float>& in = k.quiet ? q : g;
        Render ra = run(a, in), rb = run(b, in);
        double d = 0, e = 0;
        for (size_t i = 0; i < ra.l.size(); ++i) { d += std::fabs(ra.l[i] - rb.l[i]) + std::fabs(ra.r[i] - rb.r[i]); e += std::fabs(ra.l[i]) + std::fabs(ra.r[i]); }
        CHECK(d > 0.02 * e, "knob %s is nearly dead (%.4f of the signal)", k.name, d / std::max(1e-9, e));
    }
    // each Effects position differs from the others
    Render r[4];
    for (int fx = 0; fx < 4; ++fx) { Settings s = defaults(); s.fx = fx; r[fx] = run(s, g); }
    for (int a2 = 0; a2 < 4; ++a2)
        for (int b2 = a2 + 1; b2 < 4; ++b2)
        {
            double d = 0;
            for (size_t i = 0; i < r[a2].l.size(); ++i) d += std::fabs(r[a2].l[i] - r[b2].l[i]) + std::fabs(r[a2].r[i] - r[b2].r[i]);
            CHECK(d > 1.0, "effects positions %d and %d sound the same", a2, b2);
        }
}

int main(int argc, char** argv)
{
    const bool print = argc > 1 && std::strcmp(argv[1], "levels") == 0;
    testLatency();
    testSilence();
    testModes(print);
    testEdgeCleansUp();
    testPrograms(print);
    testBlocksAndRates();
    testBends();
    testKnobsLive();
    testLongFeedback();
    if (g_fail) { std::printf("%d FAILED\n", g_fail); return 1; }
    std::printf("dsp_test: all passed\n");
    return 0;
}
